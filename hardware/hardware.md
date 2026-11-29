# Hardware Design
This folder contains a full schematic and PCB design in KiCAD.  The schematic is based directly on the description in the root folder of this project.  It contains the interface logic, the ESP32 module, the Status LED, WiFi Reset button and MAX93857 amplifier module.  The amplifier module has two optional-fit resistors (R8. R9) to increase or decrease the gain (volume range), although practically the default of not fitting these is likely to be sufficient.  The unit overall is powered by the USB-C interface of the ESP32 module which can also be used as a serial terminal for debugging information and for reprogramming the unit.

# PCB Layout
The PCB Layout is within 100x100mm, so convenient for low-cost production.  While this uses some surface mount parts, these are only 0805 and TSSOP parts, so relatively large pitch and easy to hand-assemble for someone with some experience of surface mount soldering. The ESP32 module is through hole.  Note that SIL female headers should be used if you want to use the 3d-printable case.  Additionally, without these, one of the mounting screws will be at best hidden under the module so cannot be used.  Onboard LEDs show status, so the 3mm LED can be considered optional.  The WiFi Reset button can also be considered optional since the UI has a reset option and the unit will self-reset into AP mode if it cannot connect to the stored WiFi network.  Finally, the MAX93857 module and speaker can be left unpopulated if you don't need audio.  I did not fit a SIL female header for this module since it's only 7 pins and access beneath is not needed.

## Parts List
| Designation    | Description                          | Source             |
|----------------|--------------------------------------|--------------------|
| U1             | 74LVC573 TSSOP                       |                    |
| U2             | 74LVC245 TSSOP                       |                    |
| U3             | 74HCT245 TSSOP                       |                    |
| U4             | 74HCT74 TSSOP                        |                    |
| U5             | ESP32 (30 pin) module                | Anchor Electronics |
| U6             | MAX93857 module                      |                    |
| R1, R2         | 1K 0805 resistor                     |                    |
| R3, R4, R5     | 4K7 0805 resistor                    |                    |
| R6, R10        | 10K 0805 resistor                    |                    |
| R7 (opt)       | 330R 0805 resistor                   |                    |
| R8 or R9 (opt) | 100K or 0R 0805 resistor to set gain |                    |
| C1, C2, C3, C4 | 100nF 0805 ceramic capacitor         |                    |
| C5             | 220uF, 16V electrolytic capacitor    |                    |
| J1 (opt)       | Centronics 36W female right angle    | Anchor Electronics |
| D1 (opt)       | Green LED, 3mm                       | Anchor Electronics |
| SW1 (opt)      | Right angle push button              | Anchor Electronics |
