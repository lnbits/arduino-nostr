# V2 development measurements

**Both profiles passed a continuous six-hour check with the same 2.0.0-beta.1 library sources.** The standard ESP32 passed the original paired run. The LilyGo ESP32-S3 failed that run and passed a separate retest. These measurements from 18–19 December 2026 used synthetic accounts and private relays on a local network. Public relay availability and production key custody are outside the scope of these tests.

## Six-hour hardware results

### LilyGo ESP32-S3 retest

On 19 December the S3 ran alone with three secure WebSocket connections and three 32 KiB PSRAM buffers. The device measured 21,600.000 seconds. The host recorded 11:18:07.363 to 17:18:06.947 UTC with no capture gaps. Both the firmware and the [release validator](../testing.md#final-continuous-qualification) passed.

| Measurement | S3 retest |
| --- | ---: |
| Verified public events | 17,344 |
| Confirmed / expected publish receipts | 5,067 / 5,067 |
| Public receipts / recipient copies / sender copies | 4,347 / 360 / 360 |
| Planned switches completed / slowest | 36 of 36 / 3,250 ms |
| Unexpected errors / relay queue overflows | 0 / 0 |
| Deliberate oversize skips / pool exhaustion | 6,679 / 0 |
| Peak concurrent receive payload | 98,304 B |
| Largest interval between polls | 396 ms |
| Minimum free internal RAM | 143,528 B |
| Minimum sampled largest internal block | 131,060 B |
| Minimum loop stack margin | 8,556 B |
| Wi-Fi signal, median and range | −42 dBm (−45 to −41) |

The relay independently verified all 720 private copies. From minutes 10–20 to the final ten minutes, median free internal RAM went from 159,244 to 159,272 B and the median largest free block from 139,252 to 143,348 B. Median free PSRAM held at 7,997,763 B.

[![S3 retest internal memory over six hours](soak-s3-retest.svg)](soak-s3-retest.svg)

[S3 retest minute data](soak-s3-retest-minutes.csv)

The corrected sketch keeps scheduling work after an uncertain delivery and still records the error. A [separate missing-acknowledgement test](#follow-up-on-the-lilygo) exercised that path. No acknowledgements went missing during this six-hour run. The S3 had a stronger signal and ran without the second board, so this comparison cannot isolate the cause of the earlier disconnects.

An earlier S3-only recording stopped after about 92 minutes when the host relay and USB recorder stopped. The relay saw the S3 reconnect and deliver both copies after roughly 13 minutes offline. The six-hour retest started from a fresh boot and excludes that partial recording.

All 99 files under `src/` matched the paired run byte for byte. The retest used the `soak-s3` environment at `f3f35b5` with the corrected test sketch and normal acknowledgements.

| Retest artifact | SHA-256 |
| --- | --- |
| Source manifest (115 files) | `b873f8ecd5f43ff53e94bfd90eda0c4bf1015fe49e000e92a4a8bb28a683419f` |
| S3 firmware | `97cb10c5cf22636526ab493e888cd808c3f7c29f2bfbab741b962d49e60179e2` |
| S3 capture | `01aa1b7ecb028c2ac4266d51c00c47297d1fc3c5d8d5cc5c8db502ce93ba5d5d` |

### Original paired run

The two boards shared a local WSS test server. The standard board used two connections and an 8 KiB shared receive buffer. The S3 used three connections and three 32 KiB external buffers. Both ran Arduino-ESP32 2.0.17 on PlatformIO espressif32 6.12.0 with a 16 KiB loop stack.

| Measurement | Standard ESP32 | LilyGo ESP32-S3 |
| --- | ---: | ---: |
| Six-hour verdict | **Passed** | **Failed** |
| Verified public events | 10,085 | 16,743 |
| Confirmed / expected publish receipts | 3,636 / 3,636 | 3,749 / 3,750 |
| Verified recipient / sender copies | 361 / 361 | 267 / 266 |
| Planned relay switches completed | 36 / 36 | 27 / 36 |
| Slowest completed switch | 2,266 ms | 4,003 ms |
| Unexpected disconnects / timeouts / unknown deliveries | 0 / 0 / 0 | 61 / 31 / 1 |
| Deliberate oversize and pool skips, combined | 5,357 | 6,478 |
| Peak receive payload, including short buffers | 8,672 B | 98,304 B |
| Largest interval between polls | 634 ms | 399 ms |
| Minimum free internal RAM | 42,524 B | 142,248 B |
| Minimum sampled largest internal block | 49,140 B | 131,060 B |
| Minimum loop stack margin | 8,780 B | 8,556 B |
| Median Wi-Fi signal | −42 dBm | −59 dBm |

The S3 recorded 93 error callbacks. A timeout can also cause a disconnect, so those callbacks do not represent 93 separate outages. The [disconnect analysis](#s3-relay-disconnects) explains the shortfall in planned switches. The last part of the S3 run exercised receive traffic and reconnection with no further scheduled publishing.

### Memory during the run

The table compares the medians during minutes 10–20 with the final ten minutes. Neither board lost more than the allowed 8 KiB in any of these measures. The S3's reduced workload after the failed send limits what can be inferred about sustained memory use under full load.

| Measurement | Standard ESP32 | LilyGo ESP32-S3 |
| --- | ---: | ---: |
| Free internal RAM | 91,224 → 91,184 B | 159,232 → 159,416 B |
| Largest internal block | 77,812 → 77,812 B | 143,348 → 139,252 B |
| Free PSRAM | None fitted | 7,997,763 → 7,997,763 B |

[![Standard ESP32 internal memory over six hours](soak-standard.svg)](soak-standard.svg)

[Standard ESP32 minute data](soak-standard-minutes.csv)

[![LilyGo ESP32-S3 internal memory over six hours](soak-s3.svg)](soak-s3.svg)

[LilyGo ESP32-S3 minute data](soak-s3-minutes.csv)

### Timing and build identification

On 19 December 2026 the standard capture ran from 03:11:30.857 to 09:11:34.755 UTC. The S3 capture ran from 03:11:31.326 to 09:11:31.860 UTC. The duration changed to six hours while the original 24-hour firmware was running. [Host observers](../testing.md#reading-the-original-six-hour-checkpoint) checked both clocks. No previous attempts were combined. The standard observer allowed 3.9 seconds for an in-progress private exchange to settle. The S3 already had a failed exchange and was captured at the first six-hour sample with an explicit failure marker.

The original source manifest contained 112 files. The following SHA-256 digests identify the tested artifacts. The updated six-hour build configuration and diagnostic changes came after the run.

| Artifact | SHA-256 |
| --- | --- |
| Source manifest | `e407712818d97fcc3d39fdfe4539f414ef6f842f635daf2142ff810063301ce7` |
| Standard firmware | `0c94b11e795c0ba297fe1df6435771e4ccf33b0ebe9a39dca33ed7fb21159850` |
| S3 firmware | `e681af9ff839f0e8e81a62bfc8787931c75a386b53fad06e05521989c77f8de2` |
| Standard capture | `5a7adfb2553600c2d3615017ce65c3251975f03b995aa6270ecba196302a7bc8` |
| S3 capture | `35c24ae6641edc74e9babada6d8223e60029c7709921bdd4fd79801181724429` |

## Other checks

| Check | Result |
| --- | --- |
| Native unit, relay simulation, independent local WSS | Passed with AddressSanitizer and UndefinedBehaviorSanitizer, with legacy messaging both disabled and enabled |
| PrivateMessages sketch on desktop | Continued after an unknown sender result, missing inboxes and a rejected recipient copy. The relay verified both copies of the final send and saw no automatic retries. |
| Two DeviceTelemetry sketches on desktop | Four signed readings accepted and decrypted. Both sketches discarded duplicate and misaddressed events. |
| Forced WSS disconnects on desktop | Both telemetry sketches recovered three times after the relay withheld acknowledgements. Each received all five peer readings once and confirmed both sends after the last reconnect. |
| Eight-second relay outage | The desktop sketches reconnected 15.008 and 15.010 seconds after the cut. Both exchanged two further acknowledged readings. |
| 16.5 seconds of silence | Both desktop clients timed out the old publish and continued over the same sockets. Late replies did not confirm a newer event. |
| Arduino CLI and PlatformIO, LilyGo ESP32-S3 | Nine examples built with each tool |
| Arduino CLI and PlatformIO, generic ESP32 | Eight applicable examples built with each tool |
| Three connections, 32 KiB, PSRAM | Short test passed on the LilyGo |
| Two connections, 8 KiB, no PSRAM | Short test passed on ESP32-D0WD-V3 |

## S3 relay disconnects

At 07:32:53.520 UTC the test relay closed the S3's authenticated WebSocket. Its outgoing queue already held 14 descriptions waiting behind a note in flight. The device authenticated again at 07:32:55.417 and requested up to ten missed events. The [relay log excerpt](incident-s3.csv) shows that sequence, the next interruption, all 36 queue overflows through 08:03 and the slowest observed pong in that interval.

| S3 observation | First four hours | Minutes 266–291 |
| --- | ---: | ---: |
| Median Wi-Fi signal | −59 dBm | −69 dBm |
| Verified notes per minute | 48.2 | 24.6 |
| Relay queue overflows | 0 | 34 |
| Note-to-pong intervals of at least 4 seconds | 10 | 356 |

The longest interval in the second window was 34.142 seconds. These times include intentional waits between fragments. The standard board held near −42 dBm and verified about 28 notes per minute in both windows. The S3 slowdown coincided with weaker signal. Traffic recovered while the signal was still around −70 dBm, so signal strength alone does not explain it.

At 07:37:47.957 the recipient's relay verified one private copy. Fifty milliseconds later the sender's relay closed its socket with a full queue. The library returned `DeliveryUnknown` for that copy. This outcome leaves delivery uncertain. The lab counted the error, then waited for two successes before scheduling another send or planned failover. The sender count stayed at 266 and the recipient count at 267. The S3 continued to receive and verify events. Its screen remained on “Inbox switch” because the test sketch used those same success counters to change the label.

### Follow-up on the LilyGo

The corrected test sketch tracks a completed send independently of whether both copies were accepted. A [separate two-minute S3 check](lost-ack-s3.csv) deliberately withheld the first sender acknowledgement. The device reported one unknown delivery. It continued publishing and completed both planned switches in 1,854 ms and 1,635 ms. The test relay verified 12 recipient and 12 sender copies. The board received 12 recipient acknowledgements and 11 sender acknowledgements.

The firmware and validator both rejected the diagnostic with 40 of 41 receipts, as intended. This verifies that the scheduler continues after a missing reply and the error stays visible. The [diagnostic instructions](../testing.md#check-a-missing-sender-acknowledgement-on-hardware) reproduce this check. The [six-hour retest](#lilygo-esp32-s3-retest) used normal acknowledgements.

## Current candidate preflight

These two-minute runs include the smaller Standard relay allocation, single-buffer publishing and Wi-Fi retry. Both boards verified a private message from two wraps of the same rumor and transmitted 13 private messages with a recipient and a sender copy each.

| Measurement | [Standard ESP32](slots-standard.csv) | [LilyGo S3](slots-s3.csv) |
| --- | ---: | ---: |
| Verified public events | 59 | 101 |
| Confirmed / expected receipts | 38 / 38 | 43 / 43 |
| Deliberate oversize / exhausted drops | 16 / 2 | 30 / 0 |
| Unexpected errors | 0 | 0 |
| Peak receive payload including short buffers | 8,606 B | 98,304 B |
| Minimum free internal RAM | 41,072 B | 145,852 B |
| Smallest sampled largest internal block | 65,524 B | 135,156 B |
| Task stack margin | 8,780 B | 8,556 B |
| Maximum timed polling gap | 619 ms | 366 ms |
| Backup promotion / return to primary | 868 / 1,994 ms | 879 / 2,418 ms |

Preflight SHA-256 digests were `9272277b18be32e9b5d0a2ba2c867fb030ab6ee97c3d198624fe713b7921d93d` for standard and `b3f3b40739a56258fca59ed92b7ec95524087c88f98fd05b9b0f35fa56b371f5` for S3.

## First preflight with reusable TLS buffers

These two-minute trials used reusable TLS record buffers and the default peer cache. Both boards completed all 13 sends to private inboxes with both copies acknowledged, switched to the backup and returned to the primary.

| Measurement | [Standard ESP32](reuse-standard.csv) | [LilyGo S3](reuse-s3.csv) |
| --- | ---: | ---: |
| Verified public events | 58 | 100 |
| Confirmed / expected receipts | 38 / 38 | 43 / 43 |
| Deliberate oversize / exhausted drops | 15 / 3 | 30 / 0 |
| Unexpected errors | 0 | 0 |
| Peak receive payload including short buffers | 8,636 B | 98,304 B |
| Minimum free internal RAM | 37,252 B | 146,032 B |
| Smallest sampled largest internal block | 61,428 B | 131,060 B |
| Task stack margin | 8,812 B | 8,556 B |
| Maximum timed polling gap | 524 ms | 394 ms |
| Backup promotion / return to primary | 961 / 2,004 ms | 688 / 2,523 ms |

Preflight SHA-256 digests were `a56c087689d25aee61bd1dd010fba5807ed5d9e2c4b57670900e5b9af9e69609` for standard and `5bdbf2de9e57a3acba74ddb95762c4a70f8e0b01d47619955446462785c1edce` for S3.

## Earlier preflight with compact encoding

Both two-minute trials below used the compact NIP-44 encoder, the default peer cache and the display with Wi-Fi signal. The full-size overlap check preceded the timed interval. Both devices sent 13 one-to-one private messages and received all 26 independent acknowledgements for those copies. They each accepted one private message from two different outer gift wraps.

| Metric | [Standard ESP32](compact-standard.csv) | [LilyGo S3](compact-s3.csv) |
| --- | ---: | ---: |
| Monitors and complete message cap | 2 × 8 KiB with a shared buffer | 3 × 32 KiB |
| Verified public events | 58 | 95 |
| Confirmed / expected receipts | 38 / 38 | 43 / 43 |
| Deliberate oversize / exhausted drops | 15 / 3 | 28 / 0 |
| Unexpected errors | 0 | 0 |
| Peak receive payload including short buffers | 8,672 B | 98,304 B |
| Minimum free internal RAM | 38,096 B | 137,272 B |
| Smallest sampled largest internal block | 28,660 B | 112,628 B |
| Stack margin | 8,812 B | 8,556 B |
| Longest timed polling gap | 521 ms | 364 ms |
| Promotion / restoration time | 1,072 / 2,019 ms | 833 / 1,796 ms |

The default PSRAM receive pool requested 98,307 bytes including terminators. Its reserved payload was 98,304 bytes. On the S3, total free PSRAM dropped from 8,113,519 B to 7,996,683 B across `begin()`, a difference of 116,836 B including other allocations. The standard board reported zero PSRAM. The S3 display and touch were active.

The application binary SHA-256 values were `095583f50346a55f4f3d0002a6b27e7783e5a77835bcd843783e4ad3e012191c` for standard and `91eead861582cd61c80d916ebc20e93df32a330ac1dc3d5d6b9d4ddd9d02476f` for S3. A preflight cannot satisfy the continuous release check.

### Repeat-peer measurements

The preflight encrypted 256 ASCII bytes and checked the decrypted bytes. Both boards measured 80 bytes per cache entry, so two entries cost 160 bytes per active key before allocator overhead. The first operation in each mode was excluded. Values are medians over the following 15 operations, in milliseconds.

| Operation | Standard disabled | Standard warm | S3 disabled | S3 warm |
| --- | ---: | ---: | ---: | ---: |
| NIP-44 encrypt | 17.134 | 1.507 | 14.548 | 0.984 |
| NIP-44 decrypt | 17.356 | 1.876 | 14.865 | 1.227 |

This comparison isolates the payload API with and without caching on v2. Signing, network time and the one-time NIP-17 wrapping keys are outside this measurement. The [reference signer changes](../README.md#reference-signer-performance-changes) informed the implementation.

## Earlier preflight after the reconnect fix

After correcting reconnect backoff, we tested a switch to the backup and a return to the original relay on both profiles. Each board also sent 13 private messages, with two independently acknowledged encrypted copies each. Both runs passed. These are two-minute preflights. Earlier measurements below document the development sequence.

| Metric | [Standard](candidate-standard.csv) | [LilyGo S3](candidate-s3.csv) |
| --- | ---: | ---: |
| Verified public events | 53 | 85 |
| Confirmed / expected receipts | 38 / 38 | 43 / 43 |
| Oversize / exhausted drops | 14 / 2 | 22 / 0 |
| Unexpected failures | 0 | 0 |
| Backup promotion | 1,055 ms | 857 ms |
| Return to primary | 1,847 ms | 1,654 ms |
| Peak receive bytes including short buffers | 8,672 | 98,304 |
| Minimum free internal RAM | 44,008 B | 138,320 B |
| Minimum sampled largest internal block | 53,236 B | 112,628 B |
| Task stack margin | 8,908 B | 8,684 B |
| Maximum polling gap during workload | 522 ms | 395 ms |

The preflight firmware SHA-256 digests were `54245425ca1a1f5064ccca93b3862f15cf8c4ada15399b201437cc2de99442ad` for the standard board and `bd9955f94d965aa890b11183c1f5785d13af0866e60f75cd8e2448e29f43a451` for the S3. The builds used 46,452 B and 46,844 B of static RAM respectively. Program storage was 1,012,593 B and 1,031,717 B.

## Initial short trials on both boards

Both builds used PlatformIO espressif32 6.12.0, Arduino-ESP32 2.0.17, the Xtensa 8.4.0 toolchain (2021r2 patch 5) and a 16 KiB Arduino loop stack. The lab disabled Wi-Fi sleep. The ESP32-D0WD-V3 revision 3.1 had 4 MiB flash and reported zero PSRAM. The LilyGo T-Display-S3 AMOLED Touch had 8 MiB PSRAM, 16 MiB flash, active display and touch with GFX Library for Arduino 1.4.7.

| Measurement | [Standard capture](qualification-standard.csv) | [LilyGo capture](qualification-s3.csv) |
| --- | ---: | ---: |
| Timed interval after setup | 120.001 s | 120.000 s |
| Verified public events by slot | 30, 24 | 35, 33, 30 |
| Publish receipts | 15 of 15 | 20 of 20 |
| Oversize drops | 22 | 38 |
| No large buffer available | 6 | 0 |
| Unexpected errors | 0 | 0 |
| Peak simultaneous receive payload | 8,192 B | 98,304 B |
| Minimum free internal RAM | 34,620 B | 138,004 B |
| Smallest sampled largest internal block | 61,428 B | 118,772 B |
| Loop task stack margin | 8,908 B | 8,668 B |
| Longest timed gap between polls | 529 ms | 361 ms |
| Longest setup gap | 525 ms | 722 ms |
| Time from failover request to verified event from backup | 1,263 ms | 2,751 ms |
| Static RAM reported by build | 46,452 B | 46,844 B |
| Program storage | 1,012,389 B | 1,031,525 B |
| Largest fitting private ASCII fixture | 2,794 B | 14,058 B |
| Complete encoded publish at that size | 7,343 B | 27,823 B |

The internal low point is the allocator's lifetime minimum. The largest free block is sampled roughly once per second and can miss a transient low point. On the standard board only 1,852 bytes separated the lifetime minimum from the provisional 32 KiB requirement. Measure this again with the application, including its peripherals.

The controlled relay sent signed notes at the limit, one byte below and one above, in single and fragmented frames. Maximum-size messages arrived concurrently with a ping and delayed continuation. The standard client skipped conflicting transfers and resumed delivery. The S3 held all three 32 KiB payloads simultaneously. Both boards restored a subscription on a backup after a planned disconnect.

The relay required NIP-42 authentication on one connection. Two inbound gift wraps produced one private message. Each device sent two private messages, temporarily switching to the recipient's inbox, restoring its monitor and sending separate sender copies. The independent nostr-tools 2.26.1 peer checked each copy. These four acknowledgements per board are included in the counts above.

A local binary search measured one-recipient NIP-17 wrapping. Padding steps, escaping, UTF-8, tags and encryption overhead affect the limit. The sizing check did not transmit the largest message. The 8 KiB and 32 KiB limits apply to the complete encoded Nostr message.

The short-test application binary SHA-256 values were `5842f5b8c13177845eb6c0c1630f48525e73c0aee7a17befee44aef1eb59db62` for the standard board and `a9b1383b783eb9dcad94909b7cbb83dc5b4392a18a23158f1c3183bfab11a6af` for the LilyGo. Firmware embeds local settings and is excluded from the package. To recheck the recorded counters in a source checkout, run the following commands.

```sh
python3 tools/report.py docs/maintainers/results/qualification-standard.csv --profile standard
python3 tools/report.py docs/maintainers/results/qualification-s3.csv --profile psram
```

Adding `--release` must reject each short capture. See the [qualification procedure](../testing.md) for the continuous check and memory thresholds.

### Timed recovery check

We repeated the short trials with the same firmware hashes after aligning the fixture clock to each authenticated board and recording host timing. Both backups issued catch-up requests with limit 10. The [standard board](recovery-standard.csv) verified 52 events, received 15 of 15 acknowledgements, and reached the backup in 3,131 ms. Its minimum free internal RAM was 44,352 B. Its receive peak of 8,668 B includes a short, separate per-connection buffer alongside the shared full buffer. The [LilyGo](recovery-s3.csv) verified 91 events, received 20 of 20 acknowledgements and reached the backup in 1,501 ms. Its minimum free internal RAM was 138,360 B. Both reported zero unexpected errors.

### Interrupted qualification attempt

The [first standard-board capture](early-close-standard.csv) recorded unknown delivery during the planned disconnect. The relay used a 500 ms delay between queuing the acknowledgement and cutting the connection. That allowed the disconnect to overtake receipt processing. Both captures were stopped and excluded from qualification. The fixture now waits for a matching pong sent in response to a fresh ping ordered after the acknowledgement. The firmware still treats a lost acknowledgement as unknown delivery.

With the same firmware and the corrected fixture the [standard board](pong-standard.csv) verified 56 events, received all 15 receipts and reached its backup in 839 ms. The [S3](pong-s3.csv) verified 98 events, received all 20 receipts and reached its backup in 1,392 ms. Each short run passed with zero unexpected errors before the continuous trial restarted.

### Recovery delay after repeated inbox switches

The [next attempt](retry-delay-standard.csv) failed its second planned failover after about ten minutes. The standard board took 17,046 ms to return to the primary, exceeding the 15,000 ms limit. Both runs were stopped. Healthy inbox connections were increasing a counter used for exponential backoff. A series of successful switches could therefore add 16 seconds of delay.

The simulator now reproduces twelve full inbox sends, each with a recipient and sender copy, followed by a return from the backup. This test failed before the change. The revised client keeps connection statistics separate from failure backoff, counts only unplanned monitor failures, and clears the penalty on subscription progress or stable operation. The original thresholds still apply.

The faster preflight returned the standard board to its primary in 1,787 ms and the S3 in 1,964 ms. The [S3 trial](short-hold-s3.csv) still failed the separate overlap requirement. With a private send about every seven seconds, the maximum payload in progress reached only 81,912 B. The fixture now holds the final continuation of maximum-size messages for 2.6 seconds, up from 1.3 seconds. The required S3 peak remains 98,304 B.

### Delayed public acknowledgement

In a [subsequent S3 capture](delayed-receipt-s3.csv), two receipts for one public event took about ten seconds and the third had not arrived by the 15-second deadline. The board correctly reported unknown delivery. The capture alone cannot distinguish network delay from queued test traffic. Both runs were excluded. The controlled peer now waits for a pong behind each complete note before sending another note on the same connection. This bounds queued traffic and provides independent timing data. The test retains concurrent transfers across relays and the original delivery deadline.

### Network timing and simultaneous traffic

With one in-flight note per relay, the [standard preflight](flow-standard.csv) verified 53 events with 38 of 38 receipts. The [S3 preflight](flow-s3.csv) verified 79 with 43 of 43 receipts. During the [next continuous attempt](backlog-s3.csv), the host queue filled at about minute 19. The host ended three monitoring connections. The allocator's low point remained at 138,224 B, and the S3 had no receive pool exhaustion. The trial failed.

The host then spread writes across smaller TLS records. A [weak-signal preflight](weak-signal-s3.csv) still timed out. With a repeater, the [standard board](throttled-standard.csv) passed. The [S3](throttled-s3.csv) delivered all 28 receipts but reached just 92,600 B of simultaneous payload during repeated inbox switches. A [trial without pacing](burst-s3.csv) reached 98,304 B but the host subsequently closed connections after its queues filled. The lab kept the bounded queue and added a dedicated simultaneous receive check before borrowing any socket. It uses paced writes and scans for the strongest access point. No delivery or failover deadline was extended.

### Standard-board private message sizing

The [standard](cache-standard.csv) and [S3](cache-s3.csv) short checks with the new cache passed. The [standard qualification attempt](sizing-standard.csv) then reached only 28,928 B of free internal memory during setup. This missed the 32 KiB requirement. Both captures were excluded.

NIP-44 now expands Base64 backwards in the output buffer. NIP-17 rejects payloads that cannot fit through both encryption steps before constructing a seal. The sizing harness also releases the preceding result before polling. The native test `compactPayloads` exercises an 18 KiB buffer budget with a successful 2,794-byte fixture and an oversized 4,096-byte input. The encoded boundary remained unchanged on both boards. See the [current candidate measurements](#current-candidate-preflight).

### S3 timeout during continuous traffic

One [S3 capture](stall-s3.csv) began at −85 dBm and ended early after four successful relay switches. At minute 34 the radio reported −88 dBm. A publish timed out around 34 minutes 30 seconds, and three results ultimately reported unknown delivery. The relay measured 16,069 ms from starting an oversized note to receiving its pong on another connection. The board's maximum polling gap was 390 ms and its minimum free internal memory was 136,616 B. These observations show a transport delay but do not isolate its cause. The entire interval was excluded from qualification. The standard board continued independently.

### Fragmentation on the standard ESP32

The [excerpt around minute 100](fragmentation-standard.csv) from the earlier ESP-TLS build shows the largest allocatable internal block falling to 16,372 B during an inbox switch. That was 12 B below the 16 KiB requirement. The board still had 84,008 B free after it restored both monitors. The largest block later grew again. The capture failed the minimum requirement and both earlier builds were retired.

The revised ESP32 transport uses Mbed TLS directly. Each monitoring slot keeps its two large record buffers while [resetting the TLS session](https://mbed-tls.readthedocs.io/projects/api/en/v2.28.6/api/file/ssl_8h/) between sockets. All slots in one client share the trust configuration. The client sets the destination hostname and performs a new handshake each time. The desktop Mbed TLS test interrupted twelve connection attempts, rejected twelve wrong hostnames and completed twenty-four trusted connections on reused slots.

### Wireless interruption and repeated sizing check

Both boards lost Wi-Fi at 03:00 GMT on 19 December, after about 4 hours 52 minutes and 30 planned recoveries each. The [standard board](offline-standard.csv) had verified 8,194 public events and the [S3](offline-s3.csv) had verified 14,073. Both reported zero signal while disconnected. The host kept recording USB samples. Neither interval counts toward qualification. The two linked excerpts cover the transition.

After a restart the [standard preflight](rejoin-standard.csv) delivered all 38 receipts, but its internal memory minimum reached 32,624 B. The firmware failed the 32 KiB check. Standard now allocates state for two relay slots, approved authentication URLs use their actual length, and publishing reuses the outgoing frame to validate the signed event. The simulator verifies an 8,192-byte publish with space for one outgoing buffer plus a terminator. The lab retries Wi-Fi after 30 seconds offline and retains failures across retries.

## Earlier development trials

The original 0.2.0 manager at `6ee395d` ran on the same S3 with the old sketch's extra queue, WebSockets 2.7.3, ArduinoJson 6.21.6 and uBitcoin 0.2.0. The [serial capture](baseline-s3.csv) covers successive 30-second stages. Only the connection port and trust anchor were adapted for the local test. The build used 74,360 B of static RAM and 1,144,245 B of flash. The redundant standalone queue accounted for 10,252 B of static allocation.

| Requested connections | Minimum free internal RAM | Loop stack margin | Longest observed gap |
| ---: | ---: | ---: | ---: |
| 1 | 219,948 B | 912 B | 5,025 ms |
| 2 | 179,880 B | 880 B | 10,033 ms |
| 3 | 140,180 B | 832 B | 15,040 ms |

The baseline shows shrinking margins and long gaps. No allocation failure was observed in that run. The old stack configuration, display driver, request mix and transport behavior differed from v2. The values do not isolate a single cause of failures or establish a like-for-like speed or memory improvement.

An [early v2 load run](client-s3-delayed.csv) received only 5 of 12 acknowledgements. We corrected the fixture's sequencing around WebSocket fragments, bounded reads to four chunks per relay visit, and disabled Wi-Fi sleep in the lab. The [subsequent 90-second trial](client-s3.csv) delivered 43 verified events from each relay, recorded 21 of 21 acknowledgements, skipped 50 deliberate oversize messages and reported zero failures. The changes were tested together.

## Desktop simulation

The macOS arm64 run used `build/sim 20231218 100000 --trace build/actions.csv` with sanitizers. A second run produced an identical 200,000-row action trace with SHA-256 `f23fb3e28d354404046156c6120bc1d8ca02c9f047a022a4ab7b11de80431639`. The same scheduler, frame reader and signature verifier run in both profiles. The fixed scenarios included allocation failure, a simultaneous maximum-size message on each relay and successful delivery immediately after draining skipped data.

| Profile | Generated steps | Reconnects | Peak receive payload | Peak tracked buffers | Tracked after teardown |
| --- | ---: | ---: | ---: | ---: | ---: |
| Standard | 100,000 | 16,134 | 8,192 B | 13,976 B | 0 B |
| PSRAM | 100,000 | 18,976 | 98,304 B | 104,961 B | 0 B |

The PSRAM simulation used 98,307 bytes of explicit external storage and peaked at 6,654 bytes of other tracked storage. The standard collision skipped one message and reported pool exhaustion. The PSRAM collision accepted all three. The counters exclude OS, TLS, stack and fixed client state. The [test guide](../testing.md) explains replay and memory budgets.

Both profiles passed the [internet outage scenarios](../testing.md#simulate-a-short-internet-outage) at 2, 15, 60 and 300 seconds of virtual disconnection.

The simulator also exercises two failures from the S3 run. With the backup occupied it drops one authenticated connection mid-message, verifies that the other two keep delivering, then checks reauthentication, catch-up and duplicate suppression on the original relay. In a separate scenario the sender's copy of a private message times out. The test scheduler starts the next exchange and preserves the failed delivery in its counters.

A Clang coverage run with NIP-04 enabled covered 2,268 of 2,471 lines (91.78%), 1,488 of 1,996 branches (74.55%) and 186 of 188 functions (98.94%). This covers native library code, including the ChaCha20 adapter. It excludes tests, sketches, system headers, vendored secp256k1 and ESP32-only code. Hardware runs supply separate evidence for the device adapter.

### Native coverage by source

| File | Lines | Branches |
| --- | ---: | ---: |
| `Nostr.cpp` | 89.42% | 62.75% |
| `Nostr.h` | 94.12% | 75.00% |
| `detail/Base64.cpp` | 100.00% | 87.50% |
| `detail/Crypto.cpp` | 95.67% | 72.55% |
| `detail/Json.cpp` | 88.20% | 71.88% |
| `detail/Json.h` | 85.71% | 70.00% |
| `detail/Legacy.cpp` | 97.01% | 72.86% |
| `detail/Messaging.cpp` | 93.41% | 68.75% |
| `detail/PeerKey.cpp` | 100.00% | 92.59% |
| `detail/PeerKey.h` | 100.00% | - |
| `detail/Platform.cpp` | 92.77% | 57.41% |
| `detail/Platform.h` | 100.00% | - |
| `detail/Publish.cpp` | 88.58% | 73.88% |
| `detail/Relay.cpp` | 90.52% | 76.24% |
| `detail/State.h` | 100.00% | 93.75% |
| `detail/Wire.cpp` | 92.58% | 80.12% |
| `detail/Wire.h` | 100.00% | - |
| `detail/chacha/chacha20.cpp` | 96.83% | 77.78% |

## Review regressions

The numbers below correspond to the findings in the original review. Test names refer to a full source checkout.

| Finding | Regression check or removed path |
| --- | --- |
| 1, 6. Credentials and secret logging | Blank public example configuration, ZIP configuration checks and filtered serial capture. The old logging and AES paths were removed. |
| 2, 3. Relay bounds and targeted sends | `unit` rejects excess primaries. `relay_simulation` checks peak sockets, target identity, wrong-source receipts and temporary inbox routing. |
| 4, 5. Decoding and event trust | `unit` covers canonical IDs, signature, author and recipient checks, published NIP-44 vectors and legacy padding sizes. `local_wss` tests independent clients and malformed encrypted input. |
| 7, 8, 9. Queue corruption, polling and delivery | The fixed string queue and blocking broadcasts were removed. `relay_simulation` checks short writes, retries, cancellation before and after writing, retention and distinct relay outcomes. Device traces show polling gaps. |
| 10, 11. Dispatch and subscriptions | `relay_simulation` checks duplicate scope, authentication challenge replacement, catch-up, live-only gaps, cancellation and backup promotion. |
| 12, 13. Framing and transport trust | `unit` covers continuation order, repeated pings, exact frame lengths, splits and pool exhaustion during growth. `local_wss` rejects the wrong hostname and root and uses a query path. |
| 14, 15, 16. Parsing, copies and filters | `unit` checks truncation, malformed Unicode, escaping and allocation failure. `scripted_recovery` exercises the portable scheduler and bounded memory. Filters are copied. |
| 17, 18. Sketches and public API | The sketch matrix builds nine examples on the S3 and eight on standard with both toolchains. The ZIP smoke test builds ReadNote in isolation. Doxygen reads the public header. |
