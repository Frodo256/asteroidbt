# asteroid-btctl
Part of my quest to make my TicWatch pro the device I want it to be. 
This is a hobby project I made for personal use and published here in case it helps someone. 
Mostly vibe coded, in case someone cares. 
I'm open to suggestions on how to improve this.

A small Bluetooth device manager for AsteroidOS 3.0 (Qt 6/QML), built for the TicWatch Pro 2020.

The app lists all nearby bluetooth devices and allows you to connect to them. Uses Bluez over D-Bus
By default the watches bt controller is bluetooth LE only.
To unlock the full potential of this app you need to set ContrrollerMode=dual in /etc/bluetooth/main.conf
This allows the watch to detect and connect to regular bluetooth devices at the cost of some battery life.

## Build and install
Cross-build with the Qt 6 nightly SDK, then install the generated .ipk on the watch with opkg.
