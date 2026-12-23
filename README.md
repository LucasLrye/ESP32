# ESP32
Project with ESP32 :
- luminous_alarm
- wifi_test
- first_test


## Requirement

Install esp idf and read the toolchain setup :  https://docs.espressif.com/projects/esp-idf/en/stable/esp32/get-started/linux-macos-setup.html#get-started-linux-macos-first-steps

```bash
sudo pacman -S --needed gcc git make flex bison gperf python cmake ninja ccache dfu-util libusb
```

## Install ESP-IDF

Check documentation at : https://developer.espressif.com/tags/esp-idf/

```bash
# 1. Import and locally sign the Espressif signing key (required once, before pacman -Syu)
curl -fsSL https://dl.espressif.com/dl/eim/eim.asc | sudo pacman-key --add -
sudo pacman-key --lsign-key 06E9A6C0325E124198C685F18B1F38BDC9383E1D

# 2. Add the EIM pacman repository to /etc/pacman.conf
sudo tee -a /etc/pacman.conf << 'EOF'
[eim]
SigLevel = Required DatabaseOptional TrustAll
Server = https://dl.espressif.com/dl/eim/pacman/$arch
EOF

# 3. Update package databases
sudo pacman -Syu

# 4. Install CLI only
sudo pacman -S eim-cli
# Or install GUI (includes CLI)
sudo pacman -S eim-gui
```

## Build

Go into your local repo of esp-idf, source the repository:
``` bash
. ./export.sh
```

You can now build your project :
``` bash
idf.py build
```
To flash into your device (you can also monitor) :
``` bash
idf.py -p /dev/ttyUSB0 flash monitor
```

# Debug
 Sometime you have to give access to the serial port :
``` bash
sudo chown $USER:$USER /dev/ttyUSB0
```

To stop monitor :

``` bash
ctrl+T X
```
