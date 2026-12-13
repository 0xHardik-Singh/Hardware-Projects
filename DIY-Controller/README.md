# Pocket Bluetooth Gaming Controller

## What It Is
A compact, pocket-sized wireless gaming controller built around an **ESP32-C3 Super Mini** that you can carry and use anywhere. It connects directly over Bluetooth (`GTA-NFS KB`) as a wireless HID keyboard for hours of reliable gaming on both PC and Android devices. You can run it over USB or add an optional battery for a fully portable wireless setup, and every button can be remapped directly in the code.

## Components Used
- **1×** ESP32-C3 Super Mini
- **4×** Tactile Push Buttons
- **1×** Analog Joystick Module (with push button)
- **3×** Micro Switches (salvaged from a computer mouse)
- **Optional:** 3.7V LiPo / Li-ion battery + charging module for cordless use

## Controls & Key Mapping

### Tactile Push Buttons
| Button Position | ESP32-C3 Pin | Mapped Key |
| :--- | :--- | :--- |
| **Up** | `GPIO 3` | `W` |
| **Down** | `GPIO 4` | `S` |
| **Left** | `GPIO 6` | `K` |
| **Right** | `GPIO 7` | `SPACE` |

### Analog Joystick Module
| Input | ESP32-C3 Pin | Mapped Key |
| :--- | :--- | :--- |
| **Up / Down** | `GPIO 0` | `J` / `LEFT SHIFT` |
| **Left / Right** | `GPIO 1` | `A` / `D` |
| **Joystick Click** | `GPIO 10` | `ENTER` |

### Mouse Micro Switches
| Switch Position | ESP32-C3 Pin | Mapped Key |
| :--- | :--- | :--- |
| **Left Switch** | `GPIO 5` | `Q` |
| **Right Switch** | `GPIO 20` | `E` |
| **Center Switch** | `GPIO 21` | `ESC` |

*(All buttons connect between their GPIO pin and `GND`. Power the joystick from `3.3V` only—never `5V`. You can remap any key in the `.ino` sketch.)*

## How to Flash & Connect
1. Open the `.ino` sketch in Arduino IDE with the **ESP32** board package installed (no extra third-party libraries required).
2. Select **ESP32C3 Dev Module** and upload the code.
3. Power on the controller and leave the joystick centered for 1 second while it auto-calibrates.
4. Open Bluetooth settings on your PC or Android phone and pair with **`GTA-NFS KB`**.

## Games Tested
- **Need for Speed: Most Wanted & Tekken Series:** The best and most fun experience with this controller.
- **GTA: San Andreas:** Very playable throughout—even combat works smoothly thanks to the game's built-in aim-lock system.
- **GTA V:** Best suited for Free Roam.
- **Android (via PPSSPP Emulator):** Pair over Bluetooth with your Android phone, install the **PPSSPP** emulator, and play PSP classics like **God of War** and **Tekken 6** on the go.

## Important Build Notes
- **Joystick Orientation:** Mount the joystick module in the right orientation during assembly; otherwise, your directional controls will be flipped. Do **not** copy the physical orientation from my build photo without checking your axis direction first. *(If an axis ends up inverted, set `reverseUD` or `reverseLR` to `true` at the top of the code.)*
- **Back Panel Insulation:** Always cover or insulate the back panel of the board so exposed solder joints and pins cannot accidentally short together while holding or pocketing the controller.