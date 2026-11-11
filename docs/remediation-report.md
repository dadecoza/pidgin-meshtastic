# Remediation report

## Scope and baseline

Work began in `/home/johannes/projects/pidgin-meshtastic` on branch `main` at
`f311404` (“Enabled RTS/DTR control for Windows port handler”). `pwd`,
`git status`, `git log -5 --oneline`, and `git submodule status` were executed.
The working tree was clean; no user changes needed preservation. A dedicated
`remediation/hardening` branch was created. All commits are local; nothing was
pushed, published, deployed, flashed, or sent to a live radio.

The initial `make` failed because the nanopb submodule was uninitialized. After
`git submodule update --init --recursive`, the unmodified baseline plugin built
successfully with GCC. The recorded nanopb commit remains
`7307ce399b81ddcb3c3a5dc862c52d4754328d38`
(`nanopb-0.4.9-34-g7307ce3`, generated headers identify `nanopb-1.0.0-dev`).

The audit covered plugin source, helpers, generated schema capacities and
message tags, both build recipes, workflows, installer, README and submodule
configuration. Generated protobuf bindings were retained. Application source
files touched by the remediation were normalized from CRLF to LF; this accounts
for substantial line churn in the earliest commit and the string-table change.

Initial tools: Debian 13, GCC 14.2.0, GLib 2.84.4, libpurple 2.14.14,
GNU make and pkg-config. MinGW GCC 14.2.0, NSIS 3.11, Valgrind 3.24.0 and
Clang 19.1.7 were subsequently installed for verification. Normal builds require
only a C compiler, make, pkg-config, libpurple/GLib development files and the
pinned nanopb submodule. Test targets add no production runtime dependencies.
Git had no author identity configured; local commits use `Codex <codex@localhost>`
through per-command configuration, without changing global Git settings.

## Confirmed defects and remediation

| Area | Confirmed defect | Implemented correction |
| --- | --- | --- |
| Security keys | Unbounded decoded-key copies, temporary leaks, tertiary admin key overwrote slot 1 | Strict canonical base64 validation and actual capacity checks; 32-byte or empty security keys; all three slots populated safely; compact admin-key count; temporary buffers freed |
| Channel settings | Unbounded name/PSK writes and local UI mutation before input validation | Validate UTF-8 name and PSK before mutation; accept only protocol key sizes; defer local update until request queues successfully; removal marks channel disabled |
| MQTT/network/user fields | Unchecked fixed-array copies; NULL empty-field values | Checked UTF-8 copies reject over-capacity strings; form NULL strings treated as empty; no silent credential truncation |
| Numeric configuration | Unbounded numeric scratch copies, unchecked sscanf, nonfinite/out-of-range coordinates, negative unsigned settings | Checked copies and complete numeric parsing; finite latitude/longitude and ADC ranges; INA address range; reject negative unsigned values and oversized Bluetooth PINs |
| Configuration selections | Dereferences of absent selected list entries | Validate required selections before reading them; custom/unselected timezone preserves the prior value |
| GPS | Poll interval handler wrote gps_enabled twice | Save gps_update_interval and synchronize deprecated GPS enable flag with gps_mode |
| Outgoing text | strlen bytes copied into 237-byte array without length check | Reject invalid UTF-8 and payloads above conservative current 233-byte protocol limit; send return codes propagate to Pidgin |
| Incoming text | Length-delimited payload treated as a C string | Bound length, reject embedded NUL/invalid UTF-8, allocate terminated copy, escape markup, free after display |
| Usernames | Assumed @ exists and copied into small stack buffers | Validate last delimiter/nonempty target; allocate target and renamed username dynamically |
| Display buffers | Unbounded notification aliases, channel/time output, generated channel name leak | Bounded formatting/copies; explicit time-buffer capacity; borrowed aliases; validated remote strings |
| Protobuf encoding | ToRadio stream advertised 512 bytes after a four-byte offset in a 512-byte array | Allocate 512 payload bytes plus separate header capacity; bound streams; check every encoder result |
| Decode failures | Config callbacks ignored decode failures | Return before using failed decodes; malformed FromRadio cannot apply partially decoded state |
| Receive framing | Lost fragmented headers; synchronous reads for remaining header bytes | Per-connection incremental state machine; arbitrary read fragments, noise, overlap in magic bytes, multiple frames, maximum length, empty protobuf no-ops and invalid-length recovery |
| Writes | One write assumed to send everything | Bounded 64 KiB local queue; retain unsent bytes; POSIX readiness watch, EINTR/EAGAIN/EWOULDBLOCK handling; socket SIGPIPE suppression |
| TCP startup | Blocking connect on UI thread | libpurple asynchronous proxy connector, cancellable on disconnect |
| Windows serial | Synchronous I/O and incomplete error checking | Persistent overlapped read/write buffers, events and completion polling; Win32 errors checked; RTS/DTR retained; cancel I/O before freeing buffers |
| Descriptor ownership | Zero-initialized fd could close stdin; failed paths leaked; Windows sockets used CRT operations | fd starts at -1, HANDLE at INVALID_HANDLE_VALUE; platform-appropriate socket closure; idempotent transport cleanup |
| Timers and watches | Untracked initial-config timer, stale callback risk | Track and cancel startup/status/heartbeat/pending/Windows timers and read/write watches; cancel pending TCP connection |
| Buddy ownership | me separately freed although it aliases buddy proto_data; replacement allocation invalidated aliases | Buddy owns its data, me borrows it; reuse buddy allocation; buddy-free callback; disconnect clears buddy data and connection pointer |
| Dialog ownership | Cancel leaked state; dialogs retained account/buddy pointers | Track dialogs; free on Save/Cancel/disconnect; re-resolve stable buddy name before Save |
| Acknowledgements | Single account callback/data overwritten by concurrent operations | Registry keyed by nonzero packet ID; independent state, destination/channel, stable IM peer, monotonic timestamps/deadlines, bounded outstanding count |
| Response matching | Unrelated routing/admin responses could invoke current callback | Match request ID, admin source/tag/subtype/channel; ignore unknown IDs and duplicates; retain requests after relay-only successes; operation-specific timeout reporting |
| Config synchronization | Completion nonce not checked | Track synchronization request and accept only its completion nonce |
| Traceroute | No reliable pending completion | Match successful response to originating request and free its pending state |
| UI allocations | Dynamic labels, format strings, base64 fields and timezone elements leaked | Free copied temporary values; bounded interned numeric choices; static timezone elements; mask credential fields |
| Build | Misspelled source dependency variable allowed stale .so | Source/header dependencies corrected; warning-clean Linux/Windows builds; explicit math library; DESTDIR support and clean targets |
| CI | Every push/PR could publish a release with write permissions | Read-only build jobs, immutable action revisions, verified Windows archives, tests/analysis, separate explicit-release upload jobs |

No `strcpy`, `strcat`, `sprintf` or `memmove` calls remain in application code.
Remaining memcpy operations copy same-type structures, decoded keys with checked
sizes, bounded parser payloads, queued serial chunks, or payloads produced by
capacity-limited encoders. String lengths are taken only from locally owned or
API-provided terminated strings; nanopb strings are bounded and termination/
UTF-8 checked at the relevant UI entry points. Encoded key values, private keys,
channel PSKs, credentials and outgoing message contents are not logged.

## Architecture and ownership

The plugin registration and UI/configuration behavior remain in `meshtastic.c`.
Only small testable modules were extracted: `mt_framing`, `mt_safety`, and
`mt_pending`. The request registry owns each record and its callback state.
Taking a record transfers ownership to the dispatcher; timeout extraction does
the same. Disconnect destroys the remaining registry. Callback scratch fields
remain in the account only as synchronous staging/adaptation for existing menu
callbacks; outstanding operations never rely on those fields retaining state.

The registry caps requests at 1,024 and uses 120-second monotonic deadlines.
Random packet IDs are checked against outstanding IDs. Queue acceptance is local
success; radio acknowledgement is reported separately and is not a verified
end-to-end receipt. Relay-only direct-message success does not complete a request.
Admin queries await their matching admin response rather than a routing success.
Passkeys are cached by destination and erased/freed on replacement/disconnect.
The device still enforces its own approximately five-minute passkey validity.

A stream without a checksum cannot identify every corrupted but plausible length.
Such a frame consumes its announced length before protobuf rejection; subsequent
headers can then resynchronize. An incomplete frame is discarded on disconnect
and a fresh connection starts with a reset parser. No blocking wait for additional
receive bytes was introduced. Windows cancellation completion is polled by a detached cleanup timer which owns
only the retained OVERLAPPED storage; account/connection references are cleared
and buffers/events are released without waiting on the UI thread. Plugin unload
is refused while such cleanup is pending so its timer code cannot be unloaded.
A Windows driver that never completes cancellation can retain this small cleanup
state and pin the plugin until process exit; runtime driver validation is required.

## Executed tests and build results

The final suite has 11 GLib test groups: 3 core and 8 plugin groups. Tests exercise
production functions, with wrappers only around UI notification/error calls,
request closure, and buddy-list root discovery. Watches/timers use a minimal
in-memory libpurple event-loop adapter. The suite never touches a physical radio.

- Framing: complete frame, one-byte header/payload fragments, split payload,
  back-to-back frames in one feed, noise/overlapping magic, oversized and empty
  lengths, maximum 512-byte payload, reset during every incomplete-frame position.
- Validation: boundary strings, oversized and NULL strings, invalid/noncanonical
  base64, decoded 33-byte keys, short PSKs, invalid UTF-8, embedded NULs and
  nonterminated byte arrays, nonfinite/out-of-range/trailing-junk numeric input.
- Plugin lifecycle: 100 failed serial opens and socket cleanup cycles; all tracked
  timer/watch IDs removed; outstanding requests/dialogs freed; repeat close safe;
  real pseudo-terminal successful open, nonblocking mode and descriptor cleanup.
- Transport: actual nonblocking socket pair with a deliberately small send buffer
  forces partial writes; all 60,000 test bytes are delivered without loss and the
  write watch is removed after draining.
- Requests: simultaneous records, out-of-order/duplicate/unknown routing ACKs,
  relay success, expiry, disconnect cancellation, concurrent admin queries to the
  same node, wrong-source and wrong-subtype responses, duplicate admin responses.
- Configuration: decoded outgoing security request contains three distinct admin
  keys; malformed private key does not enqueue a request. Outgoing 233-byte text
  succeeds; oversized/NULL text fails. Username delimiter/empty-target cases fail.
- Compatibility: unknown protobuf varint field is skipped; config request nonce is
  encoded and wrong completion nonce ignored; failed FromRadio decode cannot apply
  partial my_info state.

Verification commands and results:

| Command/check | Result |
| --- | --- |
| Baseline make after submodule initialization | Passed |
| make clean; make -j2 | Passed on Debian 13/GCC 14.2.0, -Wall -Wextra -Werror |
| make test | All 11 groups passed |
| make test-sanitize | All 11 groups passed under AddressSanitizer + UndefinedBehaviorSanitizer, detect_leaks=1 |
| make test-valgrind | Passed; zero reported errors, definite/indirect/possible lost bytes in executed tests; GLib/libpurple process-global reachable allocations remain |
| make analyze | Passed after corrections, no analyzer diagnostics; analyzer findings configured as errors |
| Windows cross build | Passed, i686-w64-mingw32 GCC 14.2.0, -Wall -Wextra -Werror, original GLib 2.28.8/Pidgin 2.14.1 SDK |
| makensis installer build | Passed, NSIS 3.11; PE32 DLL and installer produced |
| SDK archive integrity | All five pinned SHA-256 checks passed |
| Git diff whitespace checks | Passed |

Earlier static analysis found missing buddy guards and UI ownership problems that
were corrected. Clang 19 initially crashed while rendering a caret diagnostic;
`-fno-caret-diagnostics` avoids that renderer bug and leaves analysis enabled.
Early test failures (missing form fields in the test fixture, and a Makefile
recipe override while adding tests) were fixed rather than suppressed.

These results do not assert a full interactive Pidgin session, Windows runtime,
Ubuntu runtime, GitHub-hosted workflow execution, exhaustive allocation-failure
injection, or hardware/firmware validation. The SDK archive hashes were computed
from HTTPS downloads used for this run; they pin reproducible inputs, not an
independent upstream signature/provenance verification. Distribution build tools
remain distribution-managed rather than bit-for-bit pinned containers.

## Meshtastic compatibility investigation

Sources were read from the official upstream repositories, pinned for this audit:

- Protobufs: [`4c80682b3b441a4cebab9f3e5c3097857cb5c81d`](https://github.com/meshtastic/protobufs/tree/4c80682b3b441a4cebab9f3e5c3097857cb5c81d).
- Firmware: [`b8928ec6921c9aeff094bc352cdf52eadbf1c2d2`](https://github.com/meshtastic/firmware/tree/b8928ec6921c9aeff094bc352cdf52eadbf1c2d2).
- Official [streaming client API](https://meshtastic.org/docs/development/device/client-api/).

These HEAD revisions are comparison snapshots, not a declaration that every
feature is released or enabled on every current device. The repository's
original generated schema import was committed as `e8da56a` on 2024-12-04;
its exact upstream source revision and original generation command are absent.
No bindings were regenerated and no unsupported provenance was invented.

### Confirmed wire/schema differences

1. Upstream [mesh.proto](https://github.com/meshtastic/protobufs/blob/4c80682b3b441a4cebab9f3e5c3097857cb5c81d/meshtastic/mesh.proto)
   and [mesh.options](https://github.com/meshtastic/protobufs/blob/4c80682b3b441a4cebab9f3e5c3097857cb5c81d/meshtastic/mesh.options)
   use a 233-byte application payload; bundled definitions use 237. Sending is
   now restricted to 233 while receive decoding retains the old capacity.
   New routing `ack_proof`, signature and other envelope fields are absent from
   the bundled bindings. Unknown fields are skipped, so acknowledgements can be
   displayed but their newer cryptographic proofs cannot be verified.
2. Upstream [admin.proto](https://github.com/meshtastic/protobufs/blob/4c80682b3b441a4cebab9f3e5c3097857cb5c81d/meshtastic/admin.proto)
   retains the relevant request/response tags, session_passkey tag 101 and
   SESSIONKEY_CONFIG enum 8. Config response subtypes are one-based tags. New
   module types and lockdown_auth tag 104 are absent from the bundled API.
3. Upstream [config.proto](https://github.com/meshtastic/protobufs/blob/4c80682b3b441a4cebab9f3e5c3097857cb5c81d/meshtastic/config.proto)
   retains 32-byte public/private keys and up to three admin keys. It adds a
   packet-signature policy the old binding cannot round-trip. gps_enabled is
   deprecated; the handler now also sets the already-bundled gps_mode. New role,
   region and module enum values are not all exposed by the existing menus.
4. Upstream [channel.proto](https://github.com/meshtastic/protobufs/blob/4c80682b3b441a4cebab9f3e5c3097857cb5c81d/meshtastic/channel.proto)
   retains short names and 0/1/16/32-byte PSK encodings. channel_num is deprecated
   in favor of LoRa configuration. This remediation keeps existing channel indices
   and validates against the actual bundled name capacity.

### Confirmed firmware constraints

The pinned [AdminModule.cpp](https://github.com/meshtastic/firmware/blob/b8928ec6921c9aeff094bc352cdf52eadbf1c2d2/src/modules/AdminModule.cpp)
requires an authorized PKI sender for remote key-based administration, or an
explicitly enabled legacy admin channel. Feature-gated builds additionally require
connection authorization/storage unlock; the plugin has no lockdown authentication
UI or message support. Session keys remain short-lived. Remote private-key reads
can be redacted, and newer node identity/key rules can constrain key replacement.
This plugin leaves authorization enforcement to firmware and does not bypass it.

### Outstanding high-priority compatibility limitations

- **New configuration fields can be lost on save.** Nanopb does not preserve
  unknown fields when decoding into these fixed structures. Saving a complete
  older structure to newer firmware may reset a newly introduced policy/setting.
  A version-qualified schema update or raw-field-preserving configuration design
  is needed before claiming safe configuration editing on all current firmware.
- **Authenticated receipt proofs are unsupported.** Matching packet IDs prevents
  accidental cross-request completion; it is not sender authentication. A party
  capable of forging a matching mesh packet may still spoof a routing result.
  Success wording now explicitly avoids claiming verified delivery.
- **Lockdown/PhoneAPI authentication is unsupported.** Such builds can refuse or
  redact configuration. Supporting them requires a reviewed authentication flow,
  newer bindings and hardware tests; an automatic radio-setting change is not an
  appropriate remediation.
- **Remote PKI administration needs hardware qualification.** Existing key/channel
  behavior is retained, but no matrix of firmware versions or authorization modes
  was exercised here. Legacy admin-channel precedence is not silently changed.
- **New enum values and large config responses:** old UI options remain bounded;
  known fields larger than bundled nanopb capacities fail decoding cleanly. Frames
  over 512 payload bytes are rejected. Reopening a dialog obtains a fresh session
  key; saves from old dialogs may fail after firmware key expiry.

No minimum/maximum firmware version is asserted from source inspection alone.
Messaging and configuration APIs should be qualified against specific firmware
releases before a supported-version claim is published.

## Remaining verification and recommendations

1. Run interactive Linux and Windows Pidgin 2 tests on an isolated test radio:
   serial open/close, COM10+ enumeration, preserved RTS/DTR levels, unplug during
   header/payload/output, slow/partial writes, radio restart and reconnect.
2. Test real asynchronous TCP connection success, refusal, cancellation, EOF,
   proxy behavior and reconnect in Pidgin. Automated tests currently use local
   sockets/pseudo-terminals and an in-memory event-loop adapter.
3. Hardware-test simultaneous direct/channel/admin requests and out-of-order
   responses across multiple nodes. Verify failure appears in the correct UI,
   request timeout semantics, admin passkey expiry, and authorized PKI/legacy
   channel modes. Treat timeout after a state-changing request as unknown outcome.
4. Test configuration dialogs interactively, including cancellation, disconnect
   with dialogs open, node removal while editing and long-lived dialogs. Unit
   tests cover lifecycle cleanup and key serialization but not every UI widget.
5. Establish a firmware compatibility matrix. Before regeneration, select a
   specific upstream protobuf commit and compatible nanopb generator/runtime,
   vendor its `.proto`/`.options` inputs, record the exact tool versions and
   generation commands, and add cross-version wire fixtures. The current runtime
   pin must not be treated as proof that arbitrary future generated files work.
6. Implement authenticated acknowledgement and lockdown flows only with a
   separate reviewed design; retain current explicit unverified status wording.
7. Move additional configuration code into modules only as tests justify it.
   Keep future platform transport work behind the existing event-loop contract.
   Add a Windows runtime CI environment when practical and rotate pinned legacy
   SDK inputs after establishing a maintained replacement.

There are no known remaining instances of the reported unchecked buffer copies,
fragmented-header parser defect, single-outstanding-request limitation or startup
timer use-after-free path. The compatibility and runtime limitations above remain
explicitly unresolved; passing host tests does not establish hardware correctness.

## Local implementation commits

The documentation commit follows these implementation commits on the same branch.

| Commit | Change |
| --- | --- |
| `d53668a` | fix: validate protobuf and configuration buffer lengths |
| `cf90aad` | fix: implement incremental framing and queued partial writes |
| `877a952` | fix: make connection and dialog cleanup deterministic |
| `280f545` | fix: match concurrent requests and callbacks by packet id |
| `b47bfd3` | fix: validate configuration forms and use asynchronous transports |
| `936fb2f` | test: exercise lifecycle partial writes and acknowledgement dispatch |
| `79f3230` | fix: release UI temporaries and cover admin and serial boundaries |
| `ff44c0a` | ci: verify builds and restrict release writes to explicit releases |
| `feb7fe5` | fix: correlate configuration sync and complete traceroute requests |
| `4660f6c` | test: verify config nonces and schema decoding failure isolation |
| `483fbb2` | fix: release cancelled Windows serial IO without blocking the event loop |
| `fc47ce6` | fix: keep serial cleanup callbacks loaded until cancellation completes |
| `7603409` | fix: report admin encoding failures and guard frame callback capacity |
