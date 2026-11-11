![Pidgin logo](https://raw.githubusercontent.com/dadecoza/pidgin-meshtastic/refs/heads/main/nsis/pidgin-meshtastic.ico)

# a Meshtastic plugin for Pidgin

Make sure you already have [Pidgin](https://pidgin.im/install/) installed.

The Windows installer for the plugin is available [here](https://github.com/dadecoza/pidgin-meshtastic/releases/latest/download/pidgin-meshtastic-setup.exe).

Precompiled libraries for Windows and Linux can be found under [releases](https://github.com/dadecoza/pidgin-meshtastic/releases).


## Installation

### Debian
```shell
sudo apt-get update
sudo apt-get install pidgin-dev git
git clone https://github.com/dadecoza/pidgin-meshtastic.git --recursive
cd pidgin-meshtastic
make
sudo make install
sudo adduser $USER dialout
 ```

### Arch
[AUR Package](https://aur.archlinux.org/packages/pidgin-meshtastic-git) (Thanks [timttmy](https://github.com/timttmy))

### Windows
[Windows Installer](https://github.com/dadecoza/pidgin-meshtastic/releases/latest/download/pidgin-meshtastic-setup.exe)

# Adding the account
![Account screenshot](https://dade.co.za/images/account.png)
* *Protocol*: Meshtastic
* *Username*: this can be anything, your radio will update the username once connected
* *COM port or IP address*: Typically "COMx" on Windows, or "/dev/ttyUSBx" on Linux. It can also be a valid IPv4 address for socket connections.
* *Local Alias*: Can be left empty, it will populate on first connect.

# Usage
![Menus screenshot](https://dade.co.za/images/menus.png)
* Right-click on a node and navigate to the "Meshtastic" menu item for Meshtastic-specific actions.
* These actions will be applied to your local node (indicated by the blue flag) or any remote node where you have admin access.
* A note on admin access: The legacy admin channel will take precedence over admin keys. This means that if you want to administer newer nodes with admin keys configured, you must ensure the admin channel is disabled or you will get the "no channel" error message.




## Supported platforms and protocol scope

This is a Pidgin **2/libpurple 2** plugin, supporting Linux serial devices and IPv4
TCP connections, plus 32-bit Windows Pidgin serial COM ports and TCP. It is not a
Pidgin 3 plugin. The remediation was built on Debian 13 with libpurple 2.14.14
and cross-compiled with the Pidgin 2.14.1 Windows SDK. Windows runtime and radio
hardware tests remain necessary.

The bundled nanopb definitions date from the repository's December 2024 import;
the original Meshtastic protobuf revision is not recorded. They include PKI and
session-passkey fields, but do not implement all current firmware features.
Outgoing application payloads are limited to **233 UTF-8 bytes** for compatibility
with current firmware (the bundled schema permits 237). Incoming text is bounded,
validated, and escaped before display. Invalid or oversized messages are rejected
without truncation.

Current firmware adds authentication, signature and configuration fields absent
from these bindings. In particular, firmware builds requiring PhoneAPI lockdown
authentication are unsupported. Unknown protobuf fields can be read and skipped,
but are **not preserved when a configuration is saved**. Avoid editing configuration
on unqualified newer firmware: a whole-configuration write can reset new fields.
No specific firmware release has been hardware-qualified by this remediation.
See [the remediation report](docs/remediation-report.md) for pinned upstream
comparisons and outstanding compatibility risks.

## Development builds

On Debian/Ubuntu, install the normal distribution dependencies without forcing
broken package dependencies:

```sh
sudo apt-get install build-essential pkg-config libpurple-dev libglib2.0-dev git
git submodule update --init --recursive
make -j2
make test
make test-sanitize
```

The nanopb submodule is pinned to
`7307ce399b81ddcb3c3a5dc862c52d4754328d38`; no generator is needed for normal builds.
ASan and UBSan are used only by the sanitizer test target. Production builds do
not link sanitizer runtimes. GCC and Clang are supported. Optional checks:

```sh
sudo apt-get install valgrind clang
make test-valgrind
make analyze
make clean
```

Tests use socket pairs, a pseudo-terminal and small libpurple UI wrappers. They
do not discover, open or configure real radios. `make analyze` treats analyzer
findings as failures; Clang's caret rendering is disabled to avoid a Clang 19
diagnostic-rendering crash, without disabling any checks.

Install system-wide with `sudo make install`, or install the plugin locally:

```sh
mkdir -p ~/.purple/plugins
cp libmeshtastic.so ~/.purple/plugins/
```

The system install also installs the supplied protocol and signal icons.
`PLUGIN_DIR`, `DATA_DIR`, and `DESTDIR` may be overridden for packaging.

### Windows cross build

The current reproducible SDK recipe uses Pidgin 2.14.1, GLib 2.28.8, gettext
0.18.1.1 and zlib 1.2.5 development archives. These are **build inputs**, not a
recommendation to install old runtime libraries. Use a maintained Pidgin 2 runtime.
The checked SHA-256 hashes pin the exact upstream archives used for validation.

```sh
sudo apt-get install gcc-mingw-w64-i686-win32 nsis unzip curl
ci/prepare-windows.sh /tmp/pidgin-meshtastic-deps
make -f Makefile.mingw \
  PIDGIN_TREE_TOP=/tmp/pidgin-meshtastic-deps/pidgin-2.14.1 \
  GTK_TOP=/tmp/pidgin-meshtastic-deps/glib
makensis -DPRODUCT_VERSION=nightly-local nsis/pidgin-meshtastic-installer.nsi
```

The outputs are `libmeshtastic.dll` and `pidgin-meshtastic-setup.exe`. Existing
custom SDK paths and compiler overrides remain available. The COM path supports
ports above COM9; RTS and DTR remain enabled. Serial reads and writes use overlapped
Win32 operations, polled by the libpurple timer.

## Connections and troubleshooting

In Pidgin's account editor, enter a display username and a connection target in
“COM port or IP address”. Internally these form `name@target`. A missing or empty
target is rejected. Examples: `/dev/ttyUSB0`, `/dev/ttyACM0`, `COM12`, or an IPv4
address such as `192.168.1.50`. TCP uses port **4403**. Serial uses **115200 8N1**.
IPv6 and BLE are not implemented. TCP connection setup uses libpurple's asynchronous
connector, including its proxy settings.

- On Linux, check device permissions and `dialout` membership; log in again after
  changing groups. Close any other application holding the serial port.
- On Windows, check the COM port in Device Manager and close other serial clients.
- For TCP, verify reachability and that the radio has its TCP API enabled. The
  plugin does not enable it or change network configuration automatically.
- Requests time out after 120 seconds. A timeout means delivery is unknown, not
  proof that the radio did not apply an operation. Check state before retrying.
- Local queue acceptance, a radio acknowledgement, and end-to-end delivery are
  different. Broadcast acknowledgements do not confirm delivery to every node;
  routing acknowledgements are not cryptographically verified by these bindings.
- Administrative operations require authorization on the destination radio.
  Session passkeys are stored separately for each node and cleared on disconnect.
  Passkeys expire in firmware; reopen a configuration dialog to request a fresh
  passkey if a save is rejected after leaving the dialog open.
- Keys must use canonical padded base64. Public/private/admin keys are empty or
  32 decoded bytes; channel PSKs are 0, 1, 16 or 32 decoded bytes. Strings must fit
  their schema byte capacities. Invalid forms are rejected and must be reopened.
- Do not include keys, credentials or message contents in bug reports. The plugin
  no longer logs outgoing message bodies. Redact any radio-originated diagnostics
  before sharing them.

## CI and releases

Pull requests, pushes and manual runs verify builds and upload artifacts. Linux
also runs tests, ASan/UBSan, Valgrind and static analysis. The Windows job builds
the DLL and installer; it does not run them. Build jobs have read-only repository
permissions. Only an explicit GitHub release `published` event attaches artifacts
to that existing release. Ordinary pushes and pull requests no longer create
nightly releases. Existing release filenames and manually chosen tags are retained.
