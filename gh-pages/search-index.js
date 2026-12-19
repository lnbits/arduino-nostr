const sections = [
  [
    "Arduino Nostr for ESP32",
    "Get started",
    "index.html#arduino-nostr-for-esp32"
  ],
  [
    "Read a public note",
    "Get started",
    "index.html#read-a-public-note"
  ],
  [
    "Arduino IDE",
    "Get started",
    "index.html#arduino-ide"
  ],
  [
    "PlatformIO",
    "Get started",
    "index.html#platformio"
  ],
  [
    "Check the output",
    "Get started",
    "index.html#check-the-output"
  ],
  [
    "Choose an example",
    "Get started",
    "index.html#choose-an-example"
  ],
  [
    "Choose a memory profile",
    "Get started",
    "index.html#choose-a-memory-profile"
  ],
  [
    "Troubleshooting",
    "Get started",
    "index.html#troubleshooting"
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
    "Arduino IDE",
    "Example sketches",
    "examples.html#arduino-ide"
  ],
  [
    "PlatformIO",
    "Example sketches",
    "examples.html#platformio"
  ],
  [
    "Keys and relay responses",
    "Example sketches",
    "examples.html#keys-and-relay-responses"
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
    "Project guides",
    "Project guides",
    "projects.html#project-guides"
  ],
  [
    "Monitor two relays",
    "Project guides",
    "projects.html#monitor-two-relays"
  ],
  [
    "Build a desk display",
    "Project guides",
    "projects.html#build-a-desk-display"
  ],
  [
    "Send telemetry between ESP32s",
    "Project guides",
    "projects.html#send-telemetry-between-esp32s"
  ],
  [
    "Leave the sensor running",
    "Project guides",
    "projects.html#leave-the-sensor-running"
  ],
  [
    "Moving from 0.2.x to v2",
    "Upgrade from 0.2",
    "migration.html#moving-from-02x-to-v2"
  ],
  [
    "Update your sketch",
    "Upgrade from 0.2",
    "migration.html#update-your-sketch"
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
    "Check the upgrade on your board",
    "Upgrade from 0.2",
    "migration.html#check-the-upgrade-on-your-board"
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
    "Message size and memory",
    "API reference",
    "api.html#message-size-and-memory"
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
    "Outcome 0 \u00b7 Accepted",
    "API reference",
    "api.html#outcome-0"
  ],
  [
    "Outcome 1 \u00b7 Rejected",
    "API reference",
    "api.html#outcome-1"
  ],
  [
    "Outcome 2 \u00b7 NotSent",
    "API reference",
    "api.html#outcome-2"
  ],
  [
    "Outcome 3 \u00b7 DeliveryUnknown",
    "API reference",
    "api.html#outcome-3"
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
    "Error code 0 \u00b7 Configuration",
    "API reference",
    "api.html#error-code-0"
  ],
  [
    "Error code 1 \u00b7 Allocation",
    "API reference",
    "api.html#error-code-1"
  ],
  [
    "Error code 2 \u00b7 Oversize",
    "API reference",
    "api.html#error-code-2"
  ],
  [
    "Error code 3 \u00b7 PoolFull",
    "API reference",
    "api.html#error-code-3"
  ],
  [
    "Error code 4 \u00b7 Timeout",
    "API reference",
    "api.html#error-code-4"
  ],
  [
    "Error code 5 \u00b7 Protocol",
    "API reference",
    "api.html#error-code-5"
  ],
  [
    "Error code 6 \u00b7 InvalidEvent",
    "API reference",
    "api.html#error-code-6"
  ],
  [
    "Error code 7 \u00b7 Disconnected",
    "API reference",
    "api.html#error-code-7"
  ],
  [
    "Error code 8 \u00b7 Gap",
    "API reference",
    "api.html#error-code-8"
  ],
  [
    "Error code 9 \u00b7 AuthRequired",
    "API reference",
    "api.html#error-code-9"
  ],
  [
    "Error code 10 \u00b7 AuthDenied",
    "API reference",
    "api.html#error-code-10"
  ],
  [
    "Error code 11 \u00b7 InboxUnavailable",
    "API reference",
    "api.html#error-code-11"
  ],
  [
    "Error code 12 \u00b7 Busy",
    "API reference",
    "api.html#error-code-12"
  ],
  [
    "Error code 13 \u00b7 Crypto",
    "API reference",
    "api.html#error-code-13"
  ],
  [
    "Error code 14 \u00b7 Closed",
    "API reference",
    "api.html#error-code-14"
  ],
  [
    "Error code 15 \u00b7 Notice",
    "API reference",
    "api.html#error-code-15"
  ],
  [
    "Memory counters",
    "API reference",
    "api.html#memory-counters"
  ],
  [
    "Boards and libraries",
    "Boards and libraries",
    "dependencies.html#boards-and-libraries"
  ],
  [
    "ESP32 setup",
    "Boards and libraries",
    "dependencies.html#esp32-setup"
  ],
  [
    "LilyGo display",
    "Boards and libraries",
    "dependencies.html#lilygo-display"
  ],
  [
    "Licenses and credits",
    "Boards and libraries",
    "dependencies.html#licenses-and-credits"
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
