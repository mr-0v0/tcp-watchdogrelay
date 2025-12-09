# ESP32 TCP Watchdog Relay

This project implements a Wi-Fi-connected watchdog relay system that monitors the availability of a remote server. If the server becomes unreachable, the system activates a relay to perform a reset. The device also hosts a web portal for Wi-Fi and watchdog configuration and supports long-press hardware reset of all settings.

---

## Features

- **Wi-Fi Station + Access Point fallback**
- **Watchdog functionality**: Periodically checks if a server is reachable; triggers a relay reset after repeated failures.
- **Web portal**: Configure SSID, password, host IP, port, check interval, max failures, relay delay, and max daily resets.
- **Preferences-based config persistence** (ESP32)
- **Hardware factory reset**: Long-press a GPIO pin to reset all settings
- **Flashing onboard LED during reset countdown**

---

## Hardware Requirements

- **ESP32**
- **Relay module**
- **Push-button** wired between GPIO 22 and GND
- **Onboard LED** connected to GPIO 23 (optional)

---

## Pin Configuration

| Pin        | Purpose               |
|------------|------------------------|
| GPIO 16    | Relay control output   |
| GPIO 22    | Factory reset button   |
| GPIO 23    | Onboard status LED     |

---

## Setup Instructions

### 1. Upload the Code

Upload the firmware to your ESP32 using Arduino IDE or PlatformIO.

### 2. First Boot

- If Wi-Fi credentials are missing, the device creates a SoftAP:
- SSID: TCP-WatchdogRelay
- IP: 192.168.4.1
- Connect and visit http://192.168.4.1 to configure:
- SSID / Password
- Server IP and Port to monitor
- Watchdog timing values
- Max allowed failures / resets

### 3. Normal Operation

- The device will check the configured server periodically.
- If connection fails repeatedly, it triggers the relay.
- Limits total resets per 24 hours.

---

## Reset to Defaults

### Hardware Reset
- Hold the button connected to **GPIO 22** for **5 seconds**
- Onboard LED (GPIO 23) will **flash during countdown**
- All settings are cleared and device reboots into **SoftAP mode**

---

## License

This project is licensed under the **GNU General Public License v3.0**.

You are free to:

- Use, study, and modify the code
- Distribute copies or modified versions under the same license

However, any software derived from this project must also be open source under the **GPLv3** terms.

See the full license here: [https://www.gnu.org/licenses/gpl-3.0.en.html](https://www.gnu.org/licenses/gpl-3.0.en.html)
