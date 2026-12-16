[中文](README.md) · English

# BootRelay

**Tap to enter download mode. Hold to restart.** An ESP32 or ESP32-S3 and a relay can operate a target board's power and BOOT input. Use the button at the bench or drive the same sequence from a serial terminal, CI runner or AI coding assistant.

| ESP32-S3 and relay | ESP32 controller |
| --- | --- |
| ![Bench setup](docs/s3-relay.jpg) | ![D13 and D14](docs/esp32.jpg) |

Power the controller independently to free a USB port. A wired computer can control it over the same LAN. The target still needs a data connection to the flash host.

## Wiring

![Active-low BOOT wiring](docs/wiring.svg)

- Connect GPIO13 (D13) to a 3.3 V compatible active-low BOOT input with a pull-up. Leave it disconnected for power cycling alone.
- Connect GPIO14 (D14) to IN on an active-high relay module with a driver that accepts 3.3 V logic. Supply VCC at the module's rated voltage. Never drive a coil directly.
- Tie both supply negatives, controller, relay module and target grounds together. Connect the target supply positive to COM and NC to target VIN. Leave NO open.
- Use low-voltage DC only. Wire with power off. Check the relay without a load first. Ensure USB and UART connections cannot backfeed the target.

Release the controller's BOOT button during its own startup. A short press starts the sequence on release. Power is off for two seconds. The controller pulls BOOT low 100 ms before restoring power and releases it one second later. Holding for 1.5 seconds triggers one power cycle without asserting BOOT.

## Install

Back up the controller and select one [release image](https://github.com/xmz28/BootRelay/releases). ESP32 targets a 4 MB ESP32 Dev Module. S3 targets a 16 MB quad flash ESP32-S3 DevKitC. A merged image overwrites settings. Replace COM5 and run only the matching write command.

```sh
python -m pip install -r requirements.txt esptool
python -m serial.tools.list_ports -v
python -m esptool --chip esp32 --port COM5 write-flash 0x0 BootRelay-v1.0.0-ESP32.bin
python -m esptool --chip esp32s3 --port COM5 write-flash 0x0 BootRelay-v1.0.0-ESP32-S3.bin
```

To build from source, run `pio run` with PlatformIO. Find firmware.factory.bin in .pio/build/classic/ and .pio/build/s3/.

## Control

The button works offline. Use 115200 8N1 and newline-terminated serial commands. STATUS checks readiness, ENTER selects download mode, RESET cycles power, INFO reports ID and IP.

Pair over serial with a 2.4 GHz SSID and password. WiFi reconnects on restart. Replace the sample port and ID.

```sh
python bootrelay.py pair COM5
python bootrelay.py setkey COM5
python bootrelay.py discover
python bootrelay.py status 0123456789ab
python bootrelay.py enter 0123456789ab
python bootrelay.py reset 0123456789ab
```

Change the default `admin` before joining a shared network. Serial access allows reading with KEY and changing with KEY followed by a space and 1–64 printable non-space ASCII characters. Run `python bootrelay.py key COM5` to display and sync after a manual change. Protect the output and plaintext keys stored on the controller and under BootRelay/admin in local user storage.

Discovery uses UDP broadcast on 32137. TCP on the same port authenticates commands and replies using HMAC-SHA256. Traffic is unencrypted. Use a trusted LAN only. If broadcasts are blocked, append `--ip ADDRESS` to a control command. The client still checks device identity. ACK means accepted. DONE means the timed sequence ended.

## Unattended flashing

Have your AI assistant or CI runner call the local CLI. Supply a trusted, independently tested writer for your board in place of my_writer.py.

```sh
python flash.py 0123456789ab -- python my_writer.py --verify
```

The host requests download mode, waits for completion and runs your command. Your writer must wait for enumeration, identify the target, write and verify with a timeout, and exit nonzero on failure. BootRelay requests a restart only on exit code zero. It stops on errors without replaying commands. For unattended use, enforce exclusive access and job timeouts and check boot logs on the host.

## Compatibility

Check boot straps for your exact [ESP32 target](https://docs.espressif.com/projects/esptool/en/latest/esp32s3/advanced-topics/boot-mode-selection.html). Some STM32 parts need BOOT0 high and require an inverter and option-byte checks. Consult [ST AN2606](https://www.st.com/resource/en/application_note/cd00167594-stm32-microcontroler-system-memory%20-Boot-mode-stmicroelectronics.pdf) before adapting the circuit.

Both controller types were tested with development firmware and one active-low target. Use the matching public client and firmware together. Other targets and third-party writers remain unverified. [Bench notes](docs/validation.md)
