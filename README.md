# en-toggle-c3

Firmware for an ESP32-C3 Super Mini that switches a sensor power rail on and off. GPIO10 drives the
EN pin of a boost/buck converter, here the one powering a set of RS485 soil probes.

- **Home Assistant:** MQTT discovery creates a "Soil probe power" device (switch + Wi-Fi signal).
  Topics: `soil_power/set` (ON/OFF), `soil_power/state` (retained), `soil_power/status` (online/offline).
- **Web page:** `http://en-toggle.local/` with buttons, plus `/on`, `/off`, `/state`.
- **Serial (115200):** `1` / `0` set EN, `a` toggle every 3 s, `s` stop, `i` status.
- The last state is kept in flash; the first boot defaults to ON so the probes keep reading.

## Build

1. Install `arduino-cli` with the ESP32 core and the PubSubClient library.
2. `cp secrets.h.example secrets.h` and fill in your Wi-Fi and MQTT login. Set `MQTT_HOST` in the sketch.
3. Plug the board in over USB and run `./flash.sh` (macOS; it builds on a RAM disk so the secrets
   never land on the main drive).

MIT licensed.
