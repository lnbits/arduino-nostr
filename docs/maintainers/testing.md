# Testing and release checks

## Desktop

Use a C++11 compiler with sanitizers, CMake 3.16 or later, OpenSSL 3 development headers, Python 3, Node 22 and npm. On macOS install Xcode command-line tools, CMake and Homebrew OpenSSL 3. From the root run the following commands.

```sh
tools/check.sh
LEGACY=ON BUILD_DIR=build-legacy tools/check.sh
CC=clang CXX=clang++ LEGACY=ON COVERAGE=ON BUILD_DIR=build-cov tools/check.sh
```

The first run installs the pinned test-only Node dependencies. The tests need to listen on loopback. They generate a temporary certificate and synthetic identities and do not contact public relays. The coverage command also needs llvm-profdata and llvm-cov from the same toolchain as Clang. It writes `build-cov/coverage.txt`. Use a new build directory for a new compiler or architecture.

| Test | Checks |
| --- | --- |
| `unit` | Byte limits, single and fragmented messages, ping, shared-pool exhaustion, extended lengths, UTF-8, JSON, canonical IDs, signatures, NIP-44 vectors and tampering, cache expiry and eviction, allocation fallback, in-place encoding, NIP-17 and optional NIP-04 |
| `sim` | Production frame codec and scheduler under split reads, partial writes, allocation failures, rollover, reconnect, backup promotion, deduplication, recovery, deadlines, retries, authentication, inbox switching and cancellation |
| `qualification_report` | Reject truncated captures, duplicate runs, resets, gaps, wrong hardware, lost progress and falling memory. Check the live checkpoint observer and failed report labels. Uses recorded short runs and temporary synthetic data. |
| `scripted_recovery` | Repeat a specified action order under a standard memory budget with no external RAM |
| `local_wss` | Real TLS, wrong-host and unknown-root rejection, an independent nostr-tools peer, both private copies, repeated wraps, a second message with the same text, an uninterrupted primary, and bidirectional NIP-04 if enabled |
| `private_message_recovery` | Run the PrivateMessages sketch over loopback WSS. Withhold a sender acknowledgement, omit each inbox in turn and reject a recipient copy. Verify that a new send succeeds and the relay receives no automatic retries or extra sends from pressing D while busy. |
| `device_telemetry` | Two copies of the DeviceTelemetry sketch send and receive over loopback WSS. The relay checks filters, signatures and NIP-44 plaintext independently. Each sketch rejects other authors and recipients and suppresses duplicates. |
| `telemetry_recovery` | Three forced connection losses after delivery and before acknowledgement. Both sketches must report uncertainty, reconnect, subscribe again and exchange two further readings without replaying lost confirmations. |
| `telemetry_offline` | The test relay stops listening for eight seconds. Both telemetry clients must try to reconnect while it is down, restore their subscriptions and exchange fresh readings. |
| `telemetry_silent` | Both sockets stay open while the relay withholds events and confirmations for 16.5 seconds. A late OK for the old sample must not confirm the new sample. |
| `tls_reuse` | Optional host build of the device TLS adapter. Interrupt a handshake and alternate matching and mismatched hostnames on all three slots, including reuse of a released spare. |

For the additional TLS test, install Mbed TLS development headers and libraries, for example `libmbedtls-dev` on Ubuntu, then run `TEST_MBEDTLS=ON BUILD_DIR=build-tls tools/check.sh`. The ordinary host client continues using OpenSSL. The extra executable uses a temporary test PEM and the same Mbed TLS connection code as the boards.

### Try telemetry without boards

After running `tools/check.sh`, use `ctest --test-dir build -R device_telemetry -V` to see both serial logs. The test compiles the [same sketch](../../examples/DeviceTelemetry/DeviceTelemetry.ino) with stand-ins for Wi-Fi, Serial, uptime and heap readings. Each process gets a different test key and sends the same reading twice. A peer should display two readings, with two different event IDs acknowledged at the sender. Two `Nostr error 6` lines per device are expected here. The test relay deliberately sends a valid signature from the wrong author and a correctly signed event with the wrong recipient. Neither should appear as a reading.

All telemetry tests start with simulated Wi-Fi unavailable. They check that a retry happens at 30 seconds and the sketch starts when Wi-Fi becomes available. A second simulated outage spans the 32-bit `millis()` rollover.

Run `ctest --test-dir build -R telemetry_recovery -V` to test a missing acknowledgement. The relay delivers each reading twice to exercise duplicate filtering, then waits for a matching pong on both sockets. For the first three readings it closes both connections without sending OK. Each sketch should print `Delivery is unknown.`, reconnect and subscribe again. Error 7 reports the disconnect and error 8 warns about a possible gap in the live-only feed. Each sketch must receive five distinct readings and two positive acknowledgements in total. The relay checks that no unconfirmed event is sent again.

### Simulate a short internet outage

A device can stay connected to its access point while the relay is unreachable. These tests run on the computer and leave your network settings alone.

```sh
ctest --test-dir build -R 'telemetry_offline|telemetry_silent' -V
build/sim 42 0
```

In the first test, both sketches lose a socket before receiving an acknowledgement. The relay stops accepting connections for eight seconds. The logs show failed reconnect attempts and a return to service after the next retry. In the second, the connection stays open but the relay goes silent for longer than the default 15-second confirmation timeout. The original result remains unknown. The sketches must process later samples and acknowledgements correctly.

The simulator runs fixed cases with no random steps. The `internetOutages` case interrupts every relay during a fragmented receive with an unconfirmed publish. It refuses all connection attempts for 2, 15, 60 and 300 seconds of virtual time, one interval at a time. Both memory profiles must release partial data, limit retries, recover a missed event once, acknowledge a new publish on every connection and return to their initial buffer use.

The hardware lab uses a relay on the local network. A failure upstream of that network can affect public relays and network time without affecting the local test. The desktop cases model relay unavailability and delayed replies. They do not simulate a particular ISP, DNS resolver or radio.

### Replay and memory

```sh
build/sim 20231218 10000 --trace build/actions.csv
build/sim 20231218 500 --profile standard --budget 24000
build/sim 42 100 --profile standard --script tests/recovery.txt --seconds 30 --internal 24000 --external 0
build/sim 20231218 100 --profile psram --realtime
```

The first argument is the seed, the second is the maximum number of generated faults per profile. Omit `--profile` to exercise both. Each scenario begins with fixed assertions. The generated phase records profile, step, virtual milliseconds, relay, action, live buffer bytes and slot number. Actions 0 through 6 are disconnect, oversize, stalled partial, duplicate, notice and ping, invalid signature and valid split event. Replay with the same seed, step count, profile, options and revision. Cryptographic randomness remains real. The seed controls the fault sequence and split boundaries.

Use `--script` with pairs of zero-based slot and action numbers, one pair per line. The script repeats until the step count or `--seconds` limit is reached. A step finishes before the time check. `--internal` and `--external` cap the two tracked allocation types separately. Explicit external receive buffers include a terminator per buffer. A zero external budget simulates unavailable PSRAM. Default-heap allocations count against the internal budget in the simulator. On the ESP32 the allocator may route some of them to external RAM.

To exercise recovery when the only backup is busy, run `build/sim 42 0 --profile psram`. This runs the fixed scenarios without random faults. In `authenticatedReconnect`, the primary drops during a 32 KiB fragmented message. Two unaffected relays deliver events while the client releases the unfinished payload. The client must sign a fresh challenge on the original relay, restore the subscription with its own cursor, suppress a replay and deliver a missed note once. This test checks the response to a dropped socket. The simulator does not model radio interference.

`--realtime` paces the random phase against elapsed wall time. By default the clock advances immediately. `--budget` caps owned text, payload and peer cache allocations in bytes. The probe deliberately fails two allocations per scenario and checks cleanup. A budget too small for the selected workload should fail an assertion or return a configuration error. Peak and retained bytes exclude the TLS implementation, C++ fixed state, host containers, stack, and the OS. Physical-board measurements remain necessary.

CI compiles sketches and runs sanitized tests with both legacy settings. The scheduled job runs 100,000 generated actions per profile and records the seed and replay file. Inspect coverage by module. A line being executed is only useful alongside an assertion for the expected behavior.

## Compile and package

Install the board and optional display library listed in [Boards and libraries](../dependencies.md). The build script copies the distributable library into a temporary project and compiles each example separately. A local GFX library can be supplied via `ARDUINO_GFX`. `PIO` can point to a PlatformIO executable outside PATH.

```sh
python3 tools/examples.py arduino
python3 tools/projects.py --compile lilygo-t-display-s3
python3 tools/examples.py arduino --standard
python3 tools/projects.py --compile esp32dev
doxygen Doxyfile
python3 tools/package.py
```

PlatformIO builds the actual project ZIPs in isolated directories. The [site guide](generating-docs.md) covers the documentation and project downloads. The standard matrix excludes the board-specific AMOLED example. The legacy sketch compiles with the module enabled. The other sketches use the default build. Package output is a reproducible ZIP under `build` containing the public examples, sources, documentation, manifests and licenses. Run the development commands from a source checkout.

## Controlled board lab

These commands are for disposable development boards and a trusted private network. Uploading replaces the selected board’s firmware. Confirm its USB port, chip and memory first. The lab uses a private seven-day certificate, known synthetic keys and a build-time clock for local tests. Public sketches use network time. Keep the private key, Wi-Fi file, firmware binaries and logs local.

1. Put `{"ssid":"your network","password":"your password"}` in `.local/wifi.json`. Use a 2.4 GHz network that permits access to the host. Run `python3 tools/configure_lab.py HOST_IPV4` with the host's numeric LAN address. It creates an ignored `lab.h` and certificate. Regenerate the configuration before long tests.
2. Run `npm ci --prefix tests/relay --ignore-scripts`. In another terminal run `node tests/relay/board.mjs`. It listens on the configured address and port 18444. Use only the test accounts. Stop the server when testing ends.
3. Select `qualification` for the LilyGo S3 or `standard-final` for a generic ESP32 without PSRAM. Build with `pio run -e qualification`. Upload with `pio run -e qualification -t upload --upload-port PORT`, replacing the environment and port as appropriate.
4. Record the trial immediately with `python3 tools/monitor.py PORT 150 > .local/short.csv` using a Python environment containing pyserial. Run `python3 tools/report.py .local/short.csv --profile psram` or select `standard`.
5. The S3 shows relay count, verified events, receipts, peak receive bytes, expected drops and failures. The footer shows the reserved pool. Tap once for internal free memory, low point, largest block, PSRAM, stack margin, longest poll gap and live Wi-Fi signal in dBm. Tap again to return. Final readings remain available after sockets close. Both pages are rotated 180° from the initial display diagnostic.

The lab uses an all-channel scan, signal-based selection, 20 MHz channel width and disabled Wi-Fi sleep. `TEST,radio` records the initial channel and signal. `TEST,rssi` records the signal each minute. A zero reading means the station is offline. If it stays offline for 30 seconds, the lab logs `TEST,wifi_retry` and requests another connection without clearing the failure count. Only signal strength continues to refresh on the Device screen after the test stops.

Setup measures 16 NIP-44 encryptions and decryptions of 256 ASCII bytes in each mode. `TEST,crypto_us` gives the cache setting, zero-based sample, encryption time and decryption time in microseconds. Compare medians of samples 1–15. Sample zero includes initial setup. The exchange checks the decrypted bytes every time. `TEST,rx_pool` gives reserved payload bytes and total free PSRAM before and after `begin()`.

Before borrowing any monitor for messaging, the lab requires simultaneous maximum-size receives. `TEST,overlap` records the peak occupancy and pool conflicts. This stage times out if the setup has not reached the required peak within 45 seconds of starting the client. Both short and continuous runs retain the same traffic schedule after setup. Only time after `TEST,start` counts toward duration.

The two-minute preflight exercises both directions of failover. It starts a private send about every seven seconds and requests a switch at 25 seconds and again at 80 seconds. This reproduces repeated inbox use between promotion and restoration. The longer run uses the slower schedule below. The `TEST,schedule` record gives the failover interval in seconds and inbox interval in milliseconds.

The serial format is `LAB,ms,stage,connected,verified,failures,free_internal,min_internal,largest_internal,free_psram,stack_margin,max_gap_ms,peak_rx,expected_drops,acknowledged,expected`. All memory figures are bytes. `TEST` lines identify vectors, private payload sizing, incoming messages, minute counters and the final result. The pre-test binary search measures ASCII wrapping for this event shape. The `TEST,start` line records the board time in milliseconds, requested duration in seconds and detected PSRAM bytes. Only time after this marker counts toward the test duration.

### Check a missing sender acknowledgement on hardware

Use a separate two-minute diagnostic on the S3. Stop the ordinary test server first. Run `node tests/relay/board.mjs --omit-first-sender-ack` and upload the `qualification` environment. Use the same monitor command as for a short trial. Stop this diagnostic server before any regular qualification run.

The relay verifies both copies of the first private send but withholds the sender's OK. The board should report one `TEST,delivery,3`, continue sending, complete both planned switches and finish one receipt short. The final firmware check and the regular validator must fail. A later successful publish cannot turn the lost acknowledgement into a success.

### Compare with 0.2.0

Use a Git checkout with commit `6ee395d`. Run `python3 tools/baseline.py` to extract only its library sources into `.local` and substitute a local certificate and port for the old hard-coded connection. The original sketches and their credentials are excluded. Run `node tests/relay/lab.mjs HOST_IPV4` for port 18443.

From the repository root, run `pio run -c tests/board/baseline.ini -e baseline` to build the old manager with its legacy dependencies. The main `platformio.ini` uses `lilygo` for the v2 transport and `client` for the full signed workload. The `panel` environment only checks the S3 AMOLED and touch.

## Final continuous qualification

After both short hardware checks pass on the same candidate, use `soak-s3` and `soak-standard` with the same board fixture. Run both for six continuous hours (21,600 seconds after setup). Choose a window free of scheduled network maintenance. Keep the host awake and the local relay running throughout. Record the candidate source revision, firmware hash, exact SDK versions, board, reset reasons and telemetry with each report.

Start the monitor on each port as soon as its upload completes. Use separate terminals, replacing the two port names with the paths for your boards. The extra minute allows for setup. The monitor exits when the board reports its final result.

```sh
python3 tools/monitor.py STANDARD_PORT 21660 > .local/soak-standard.csv
python3 tools/monitor.py S3_PORT 21660 > .local/soak-s3.csv
```

Keep the complete capture for the long runs. The monitor adds `HOST,start` and `HOST,finish` rows with Unix timestamps and independent elapsed time. A host gap over ten seconds or a discrepancy of 60 seconds or more against the device elapsed time fails the release check. The board uses a local build-time clock. The test peer aligns public event timestamps to the authenticated board clock to keep flash time from moving notes into the future. Each profile has its own clock offset.

```sh
python3 tools/report.py .local/soak-standard.csv --profile standard --release
python3 tools/report.py .local/soak-s3.csv --profile psram --release
```

The fixture sends single and fragmented notes at the profile maximum, one byte below and one above. Every 18 seconds the maximum-size fragmented notes hold their buffers concurrently. A private send with two copies borrows and restores a relay about once a minute. At 25 seconds and then every ten minutes a signed control note requests a disconnect on the second monitoring slot. After the receipt the fixture sends a unique WebSocket ping and waits for its matching pong before cutting the link. The test alternates between the primary and its explicit backup. A verified event from the replacement ends the recovery timer. All other unexpected disconnects count as failures.

Each simulated relay schedules the same traffic independently. It writes one note at a time, queues at most 14 more descriptions and uses a matching pong after each note to measure how long the device takes to consume it. A backlog beyond that bound terminates the connection and fails the trial. Other relay connections can send concurrently. The host spreads TLS writes into chunks of up to 1,360 bytes, waiting 32 ms between chunks in each write. This preserves WebSocket frame boundaries. Control replies can proceed between notes. Pong measurements include any deliberate wait before a continuation. A pong confirms progress through the WebSocket stream. The board independently verifies note signatures and counts accepted events and publication receipts.

Run `tools/report.py` through Python with the matching profile and `--release`. It rejects an abbreviated run, missing or repeated markers, reset, sample gap over ten seconds, a failed check, 180 seconds without event or receipt progress, lost acknowledgements or unmet thresholds. The following criteria were set before the continuous runs.

| Measurement | Requirement |
| --- | --- |
| Internal low point, largest sampled block, loop task stack | At least 32 KiB, 16 KiB and 2 KiB respectively |
| Final ten-minute median free internal RAM, largest block and free PSRAM | Each within 8 KiB of its median during minutes 10–20, or higher |
| Maximum polling gap during workload | At most 2 seconds |
| Planned failovers | All 36 changes reach the next relay's first verified event within 15 seconds each |
| Concurrent payloads | Standard reaches 8,192 bytes with reported exhaustion. PSRAM reaches 98,304 bytes with no exhaustion. |

Review raw trends including fragmentation and reconnects before release. A firmware change requires fresh candidate evidence.

### Export memory trends

Run these commands after qualification. Each command first runs the release validator. A successful check produces a one-minute CSV and an SVG in the selected directory. Preserve the original captures as well.

```sh
python3 tools/trends.py .local/soak-standard.csv --profile standard --output build/results
python3 tools/trends.py .local/soak-s3.csv --profile psram --output build/results
```

The chart shows the median free internal heap, the median of the largest free block and the smallest sampled largest block in each minute. The dashed line marks the 16 KiB minimum. A stable heap with a shrinking largest block can indicate fragmentation. The CSV includes sampled PSRAM, stack, signal and cumulative workload counters. A blank signal means the board did not emit an RSSI sample for that minute. Counts include setup activity.

For diagnosis, `tools/report.py` returns status 3 for a complete, consistent capture that failed a device or memory check. Missing records, incorrect timing, unaccounted receipts and invalid counters still prevent export. By default both exporters require a passing run. Add `--include-failed` to `tools/trends.py` or `tools/board_results.py` to inspect a status 3 result. The CSV, chart and board screen identify the failed run. This option cannot change the release verdict.

### Display the results offline

After both checks pass, you can replace the lab firmware with a read-only report. It includes measured counters for both boards and needs no Wi-Fi credentials or running relay. The generator validates both captures before writing `.local/soak_results.h`. Only upload to the development boards used for the test.

```sh
python3 tools/board_results.py --standard .local/soak-standard.csv --s3 .local/soak-s3.csv
pio run -d tests/results -e results-s3 -t upload --upload-port S3_PORT
pio run -d tests/results -e results-standard -t upload --upload-port STANDARD_PORT
```

Tap the LilyGo to cycle through Nostr and device figures for the S3, then the standard ESP32. The last Wi-Fi reading comes from the capture. The panel dims after 90 seconds. Tap once to restore brightness, then again to advance. Both boards print their own summary at 115200 baud every ten seconds.

### Reading the original six-hour checkpoint

The first six-hour evaluation started with a 24-hour timer in the firmware. For this case only, `tools/checkpoint.py` watches an active USB capture and the matching timestamped relay log. Start one observer per board before the six-hour mark. Keep both monitors running until the observers exit.

```sh
python3 tools/checkpoint.py .local/soak-standard.csv --profile standard --relay .local/board-relay.log --output .local/checkpoint-standard.csv
python3 tools/checkpoint.py .local/soak-s3.csv --profile psram --relay .local/board-relay.log --output .local/checkpoint-s3.csv
```

Each observer preserves the entire capture through the first settled sample after both clocks reach six hours. It appends a `HOST,checkpoint` row with the host time, device timestamp and the relay's verified recipient and sender copy counts. A pending send has at most 15 seconds to settle. No firmware end marker is added.

If a device has already reported an error and the workload cannot settle, start an additional observer with `--record-failure` and a different output path before six hours. It records the first sample at the cutoff with a distinct `HOST,failed-checkpoint` marker. That marker **always fails qualification**. A missing receipt must correspond to a recorded delivery failure for the diagnostic to be exported.

For these files, use `--release --checkpoint` with `tools/report.py`. Pass `--checkpoint` to `tools/trends.py` and `tools/board_results.py` as well. The validator checks the original minute 360 counters against adjacent samples, the relay log counts, all 36 recoveries and the same memory and timing requirements. A normal `--release` run requires the full declared duration, `TEST,final` and `HOST,finish`. Intervals from separate runs cannot be combined.
