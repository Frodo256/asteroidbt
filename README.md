# asteroid-btctl

A small Bluetooth device manager for **AsteroidOS 2.1** (Qt 5/QML), written for
the **TicWatch Pro 2020** (`catfish-ext`, 400x400 round display).

It shows nearby and paired Bluetooth devices in a scrollable list. Tap a device:

* **connected** -> disconnect it
* **paired** -> connect it
* **not paired** -> pair, trust, then connect it

Long-press a **paired** device for two seconds to forget it. A confirmation
dialog with Cancel/OK buttons appears first.

The app talks to BlueZ over D-Bus (`org.bluez`) instead of parsing
`bluetoothctl` output. That gives live `Connected`, `Paired`, and `RSSI`
updates, and it lets the app register its own `org.bluez.Agent1` for pairing.

## Screens

The UI is intentionally simple:

* Header: **Bluetooth**
* Status row: Bluetooth state, scan state, search button (radio power is
  controlled by the system Settings app, not here)
* Device list: icon, device name, address/status, connected check or busy spinner
* Empty state: Bluetooth off, scanning, no devices, or Bluetooth service missing
* Short inline error banner for failed operations

## Build

AsteroidOS 2.1 uses Qt 5. Do not use the Qt 6 nightly SDK for this app.

### 1. Install the 2.1 Qt 5 SDK

```bash
curl -LO https://release.asteroidos.org/2.1/sdk/oecore-meta-toolchain-qt5-x86_64-armv7vehf-neon-sturgeon-toolchain-nodistro.0.sh
chmod +x oecore-meta-toolchain-qt5-*.sh
./oecore-meta-toolchain-qt5-*.sh
```

The SDK installs under `/usr/local/oecore-x86_64` by default. If you cannot
write there, pass a user-writable prefix, for example
`./oecore-meta-toolchain-qt5-*.sh -y -d "$HOME/oecore-x86_64"`.

### 2. Build the package

```bash
unset LD_LIBRARY_PATH
source /usr/local/oecore-x86_64/environment-setup-armv7vehf-neon-oe-linux-gnueabi

cmake -B build \
  -DCMAKE_INSTALL_PREFIX:PATH=/usr \
  -DCMAKE_PROGRAM_PATH="$SDKTARGETSYSROOT/usr/bin"
cmake --build build --target package
```

`CMAKE_PROGRAM_PATH` makes CMake use the target sysroot's Qt tools (moc, rcc,
qmake) instead of host tools. The resulting Debian-format package is
`build/asteroid-btctl-0.1.0.ipk`.

### 3. Install on the watch

Find the watch's IP address in **Settings -> Wi-Fi** (or use the USB network
interface, usually `192.168.15.2`), then:

```bash
scp build/asteroid-btctl-0.1.0.ipk root@WATCH_IP:
ssh root@WATCH_IP "opkg install /home/root/asteroid-btctl-0.1.0.ipk"
```

For reinstall during development:

```bash
ssh root@WATCH_IP "opkg install --force-reinstall /home/root/asteroid-btctl-0.1.0.ipk"
```

The app should appear in the launcher as **BT Control**.

## Important: AsteroidOS 2.1 is LE-only by default

The 2.1 image ships `/etc/bluetooth/main.conf` with:

```ini
[General]
ControllerMode = le
```

That means:

* BLE devices (BLE sensors, BLE peripherals) are discoverable and connectable.
* Classic BR/EDR devices (most headsets, gamepads, and phones) are **not**
  discovered until Bluetooth is switched to dual mode.

The app cannot change this without root. To enable classic devices, on the
watch as root:

```bash
sed -i 's/^ControllerMode = le/ControllerMode = dual/' /etc/bluetooth/main.conf
systemctl restart bluetooth
```

Then reopen the app. This is a system-wide change, not something the app does.

## Pairing notes

The app registers an `org.bluez.Agent1` with the `NoInputNoOutput` capability.
This covers normal "Just Works" pairing and automatically accepts confirmation
and authorization requests. The agent is registered only for the duration of a
pair operation and unregistered afterwards.

Passkey/PIN-entry pairing (for example some keyboards) is not implemented yet.
For those devices the app will report a pairing failure instead of showing a
numeric dialog.

## D-Bus details

The app uses:

* `org.freedesktop.DBus.ObjectManager.GetManagedObjects`
* `InterfacesAdded` / `InterfacesRemoved`
* `org.freedesktop.DBus.Properties.PropertiesChanged`
* `org.bluez.Adapter1` (`Powered`, `Discovering`, `StartDiscovery`, `StopDiscovery`)
* `org.bluez.Device1` (`Pair`, `Connect`, `Disconnect`, `Trusted`)
* `org.bluez.Agent1` for pairing

The adapter path is discovered at runtime, so this is not hard-coded to
`/org/bluez/hci0`.

## Development

Project layout:

```text
CMakeLists.txt
asteroid-btctl.desktop.template
runscript.in
i18n/
src/
  CMakeLists.txt
  main.cpp
  bluetoothmanager.{h,cpp}
  pairingagent.{h,cpp}
  resources.qrc
  qml/
    main.qml
    DeviceRow.qml
```

The model is a `QAbstractListModel` registered as
`org.asteroid.btctl 1.0` / `BluetoothManager`.

## Known limitations

* Classic BR/EDR devices require `ControllerMode = dual` and a Bluetooth restart.
* Passkey/PIN pairing is not implemented.
* Continuous scanning is battery-heavy; the app stops discovery after 45 seconds.
* Disconnecting the paired phone also stops `asteroid-btsyncd` notification and
  weather synchronization. That is expected.
* There is no "forget device" action yet.
