# asteroid-btctl

A small Bluetooth device manager for AsteroidOS 3.0 (Qt 6/QML), built for the TicWatch Pro 2020.

Lists nearby and paired devices through BlueZ over D-Bus. Tap a device to connect, disconnect or pair; long-press a paired device to forget it. Radio power is controlled by the system Settings app.

## Build and install

Build with the Qt 6 nightly SDK:

```sh
source "$HOME/oecore-x86_64-qt6/environment-setup-armv7vehf-neon-oe-linux-gnueabi"
unset LD_LIBRARY_PATH
cmake -S . -B build-qt6 -DCMAKE_INSTALL_PREFIX:PATH=/usr \
  -DCMAKE_PROGRAM_PATH="$SDKTARGETSYSROOT/usr/bin"
cmake --build build-qt6 --target package
scp build-qt6/asteroid-btctl-0.1.0.ipk root@WATCH_IP:
ssh root@WATCH_IP "opkg install --force-reinstall /home/root/asteroid-btctl-0.1.0.ipk"
```
