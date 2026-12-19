const sections = [
  [
    "Arduino Nostr v2",
    "Get started",
    "index.html#arduino-nostr-v2"
  ],
  [
    "What's new in v2",
    "Get started",
    "index.html#whats-new-in-v2"
  ],
  [
    "Read a public note",
    "Get started",
    "index.html#read-a-public-note"
  ],
  [
    "Choose the memory profile",
    "Get started",
    "index.html#choose-the-memory-profile"
  ],
  [
    "Examples",
    "Get started",
    "index.html#examples"
  ],
  [
    "Troubleshooting",
    "Get started",
    "index.html#troubleshooting"
  ],
  [
    "Development",
    "Get started",
    "index.html#development"
  ],
  [
    "Project ideas",
    "Project ideas",
    "projects.html#project-ideas"
  ],
  [
    "Monitor two relays",
    "Project ideas",
    "projects.html#monitor-two-relays"
  ],
  [
    "Build a desk display",
    "Project ideas",
    "projects.html#build-a-desk-display"
  ],
  [
    "Send telemetry between ESP32s",
    "Project ideas",
    "projects.html#send-telemetry-between-esp32s"
  ],
  [
    "Leave the sensor running",
    "Project ideas",
    "projects.html#leave-the-sensor-running"
  ],
  [
    "Example sketches",
    "Example sketches",
    "examples.html#example-sketches"
  ],
  [
    "Run a sketch",
    "Example sketches",
    "examples.html#run-a-sketch"
  ],
  [
    "ReadNote",
    "Example sketches",
    "examples.html#readnote"
  ],
  [
    "SubscribeRequest",
    "Example sketches",
    "examples.html#subscriberequest"
  ],
  [
    "LilyGoTDisplay",
    "Example sketches",
    "examples.html#lilygotdisplay"
  ],
  [
    "Simple",
    "Example sketches",
    "examples.html#simple"
  ],
  [
    "DeviceTelemetry",
    "Example sketches",
    "examples.html#devicetelemetry"
  ],
  [
    "EncryptedEvent",
    "Example sketches",
    "examples.html#encryptedevent"
  ],
  [
    "PrivateMessages",
    "Example sketches",
    "examples.html#privatemessages"
  ],
  [
    "RelayAuth",
    "Example sketches",
    "examples.html#relayauth"
  ],
  [
    "LegacyNip04",
    "Example sketches",
    "examples.html#legacynip04"
  ],
  [
    "Moving from 0.2.x to v2",
    "Upgrade from 0.2",
    "migration.html#moving-from-02x-to-v2"
  ],
  [
    "Migrate the original sketches",
    "Upgrade from 0.2",
    "migration.html#migrate-the-original-sketches"
  ],
  [
    "Private messaging",
    "Upgrade from 0.2",
    "migration.html#private-messaging"
  ],
  [
    "Before replacing a deployed build",
    "Upgrade from 0.2",
    "migration.html#before-replacing-a-deployed-build"
  ],
  [
    "Arduino Nostr API",
    "API reference",
    "api.html#arduino-nostr-api"
  ],
  [
    "Client lifecycle",
    "API reference",
    "api.html#client-lifecycle"
  ],
  [
    "Lifetimes",
    "API reference",
    "api.html#lifetimes"
  ],
  [
    "Relay pool and wire limits",
    "API reference",
    "api.html#relay-pool-and-wire-limits"
  ],
  [
    "Subscriptions",
    "API reference",
    "api.html#subscriptions"
  ],
  [
    "Publishing",
    "API reference",
    "api.html#publishing"
  ],
  [
    "Encryption and authentication",
    "API reference",
    "api.html#encryption-and-authentication"
  ],
  [
    "Repeated exchanges with a peer",
    "API reference",
    "api.html#repeated-exchanges-with-a-peer"
  ],
  [
    "Diagnostics",
    "API reference",
    "api.html#diagnostics"
  ],
  [
    "Testing and release checks",
    "Testing",
    "testing.html#testing-and-release-checks"
  ],
  [
    "Desktop",
    "Testing",
    "testing.html#desktop"
  ],
  [
    "Try telemetry without boards",
    "Testing",
    "testing.html#try-telemetry-without-boards"
  ],
  [
    "Simulate a short internet outage",
    "Testing",
    "testing.html#simulate-a-short-internet-outage"
  ],
  [
    "Replay and memory",
    "Testing",
    "testing.html#replay-and-memory"
  ],
  [
    "Compile and package",
    "Testing",
    "testing.html#compile-and-package"
  ],
  [
    "Controlled board lab",
    "Testing",
    "testing.html#controlled-board-lab"
  ],
  [
    "Check a missing sender acknowledgement on hardware",
    "Testing",
    "testing.html#check-a-missing-sender-acknowledgement-on-hardware"
  ],
  [
    "Compare with 0.2.0",
    "Testing",
    "testing.html#compare-with-020"
  ],
  [
    "Final continuous qualification",
    "Testing",
    "testing.html#final-continuous-qualification"
  ],
  [
    "Export memory trends",
    "Testing",
    "testing.html#export-memory-trends"
  ],
  [
    "Display the results offline",
    "Testing",
    "testing.html#display-the-results-offline"
  ],
  [
    "Reading the original six-hour checkpoint",
    "Testing",
    "testing.html#reading-the-original-six-hour-checkpoint"
  ],
  [
    "V2 development measurements",
    "Hardware results",
    "results.html#v2-development-measurements"
  ],
  [
    "Six-hour hardware results",
    "Hardware results",
    "results.html#six-hour-hardware-results"
  ],
  [
    "Memory during the run",
    "Hardware results",
    "results.html#memory-during-the-run"
  ],
  [
    "Timing and build identification",
    "Hardware results",
    "results.html#timing-and-build-identification"
  ],
  [
    "Other checks",
    "Hardware results",
    "results.html#other-checks"
  ],
  [
    "S3 relay disconnects",
    "Hardware results",
    "results.html#s3-relay-disconnects"
  ],
  [
    "Follow-up on the LilyGo",
    "Hardware results",
    "results.html#follow-up-on-the-lilygo"
  ],
  [
    "Current candidate preflight",
    "Hardware results",
    "results.html#current-candidate-preflight"
  ],
  [
    "First preflight with reusable TLS buffers",
    "Hardware results",
    "results.html#first-preflight-with-reusable-tls-buffers"
  ],
  [
    "Earlier preflight with compact encoding",
    "Hardware results",
    "results.html#earlier-preflight-with-compact-encoding"
  ],
  [
    "Repeat-peer measurements",
    "Hardware results",
    "results.html#repeat-peer-measurements"
  ],
  [
    "Earlier preflight after the reconnect fix",
    "Hardware results",
    "results.html#earlier-preflight-after-the-reconnect-fix"
  ],
  [
    "Initial short trials on both boards",
    "Hardware results",
    "results.html#initial-short-trials-on-both-boards"
  ],
  [
    "Timed recovery check",
    "Hardware results",
    "results.html#timed-recovery-check"
  ],
  [
    "Interrupted qualification attempt",
    "Hardware results",
    "results.html#interrupted-qualification-attempt"
  ],
  [
    "Recovery delay after repeated inbox switches",
    "Hardware results",
    "results.html#recovery-delay-after-repeated-inbox-switches"
  ],
  [
    "Delayed public acknowledgement",
    "Hardware results",
    "results.html#delayed-public-acknowledgement"
  ],
  [
    "Network timing and simultaneous traffic",
    "Hardware results",
    "results.html#network-timing-and-simultaneous-traffic"
  ],
  [
    "Standard-board private message sizing",
    "Hardware results",
    "results.html#standard-board-private-message-sizing"
  ],
  [
    "S3 timeout during continuous traffic",
    "Hardware results",
    "results.html#s3-timeout-during-continuous-traffic"
  ],
  [
    "Fragmentation on the standard ESP32",
    "Hardware results",
    "results.html#fragmentation-on-the-standard-esp32"
  ],
  [
    "Wireless interruption and repeated sizing check",
    "Hardware results",
    "results.html#wireless-interruption-and-repeated-sizing-check"
  ],
  [
    "Earlier development trials",
    "Hardware results",
    "results.html#earlier-development-trials"
  ],
  [
    "Desktop simulation",
    "Hardware results",
    "results.html#desktop-simulation"
  ],
  [
    "Native coverage by source",
    "Hardware results",
    "results.html#native-coverage-by-source"
  ],
  [
    "Review regressions",
    "Hardware results",
    "results.html#review-regressions"
  ],
  [
    "Dependencies and source origin",
    "Dependencies",
    "dependencies.html#dependencies-and-source-origin"
  ],
  [
    "Reference signer performance changes",
    "Dependencies",
    "dependencies.html#reference-signer-performance-changes"
  ],
  [
    "reset()",
    "API reference",
    "api.html#public-header"
  ],
  [
    "resize()",
    "API reference",
    "api.html#public-header"
  ],
  [
    "assign()",
    "API reference",
    "api.html#public-header"
  ],
  [
    "load()",
    "API reference",
    "api.html#public-header"
  ],
  [
    "generate()",
    "API reference",
    "api.html#public-header"
  ],
  [
    "sign()",
    "API reference",
    "api.html#public-header"
  ],
  [
    "sharedSecret()",
    "API reference",
    "api.html#public-header"
  ],
  [
    "setPeerCacheSize()",
    "API reference",
    "api.html#public-header"
  ],
  [
    "clearPeerCache()",
    "API reference",
    "api.html#public-header"
  ],
  [
    "prunePeerCache()",
    "API reference",
    "api.html#public-header"
  ],
  [
    "init()",
    "API reference",
    "api.html#public-header"
  ],
  [
    "hasTag()",
    "API reference",
    "api.html#public-header"
  ],
  [
    "signEvent()",
    "API reference",
    "api.html#public-header"
  ],
  [
    "verifyEvent()",
    "API reference",
    "api.html#public-header"
  ],
  [
    "encrypt()",
    "API reference",
    "api.html#public-header"
  ],
  [
    "decrypt()",
    "API reference",
    "api.html#public-header"
  ],
  [
    "wrap()",
    "API reference",
    "api.html#public-header"
  ],
  [
    "unwrap()",
    "API reference",
    "api.html#public-header"
  ],
  [
    "primary()",
    "API reference",
    "api.html#public-header"
  ],
  [
    "backup()",
    "API reference",
    "api.html#public-header"
  ],
  [
    "add()",
    "API reference",
    "api.html#public-header"
  ],
  [
    "begin()",
    "API reference",
    "api.html#public-header"
  ],
  [
    "end()",
    "API reference",
    "api.html#public-header"
  ],
  [
    "loop()",
    "API reference",
    "api.html#public-header"
  ],
  [
    "identity()",
    "API reference",
    "api.html#public-header"
  ],
  [
    "allowAuth()",
    "API reference",
    "api.html#public-header"
  ],
  [
    "onError()",
    "API reference",
    "api.html#public-header"
  ],
  [
    "onDelivery()",
    "API reference",
    "api.html#public-header"
  ],
  [
    "subscribe()",
    "API reference",
    "api.html#public-header"
  ],
  [
    "unsubscribe()",
    "API reference",
    "api.html#public-header"
  ],
  [
    "publish()",
    "API reference",
    "api.html#public-header"
  ],
  [
    "publishNote()",
    "API reference",
    "api.html#public-header"
  ],
  [
    "listenDirect()",
    "API reference",
    "api.html#public-header"
  ],
  [
    "sendDirectMessage()",
    "API reference",
    "api.html#public-header"
  ],
  [
    "cancel()",
    "API reference",
    "api.html#public-header"
  ]
];
