# OLED Keychain (KeyChain-Eye)

## What It Is
A compact, battery-powered smart keychain built with an **ESP32-C3 Super Mini**, **a I2C OLED display**, and a tactile push button, battery and a slider switch.

## Functionalities
- Runs a local Wi-Fi Access Point (`KeyChain-Eye`) with a built-in web interface at `http://192.168.4.1`—no app or internet needed.
- Converts and uploads custom photos and animated GIFs straight from a phone or PC browser.
- Saves uploaded media and settings to onboard flash memory.
- Supports hardware button control and low-power deep sleep standby.

## The 3 Modes
1. **Robot Eyes Mode:** Displays animated eye expressions and moods.
2. **Photo Mode:** Shows custom uploaded images and photo animations.
3. **GIF Mode:** Plays custom uploaded animated GIFs.

## How to Change Modes
- **Using the Web Interface:** Connect your phone or PC to the `KeyChain-Eye` Wi-Fi network, open `http://192.168.4.1` in your browser, and select the mode or upload new media.
- **Using the Push Button:** press to enter or wake from deep sleep, Press the button to change from GIF mode to robotic eyes