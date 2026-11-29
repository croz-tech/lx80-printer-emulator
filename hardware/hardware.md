# Hardware Design
This folder contains a full schematic and PCB design in KiCAD.  The schematic is based directly on the description in the root folder of this project.  It contains the interface logic, the ESP32 module, the Status LED, WiFi Reset button and MAX93857 amplifier module.  The amplifier module has two optional-fit resistors (R8. R9) to increase or decrease the gain (volume range), although practically the default of not fitting these is likely to be sufficient.  The unit overall is powered by the USB-C interface of the ESP32 module which can also be used as a serial terminal for debugging information and for reprogramming the unit.

# PCB Layout
The PCB Layout is within 100x100mm, so convenient for low-cost production.  While this uses some surface mount parts, these are only 0805 and TSSOP parts, so relatively large pitch and easy to hand-assemble for someone with some experience of surface mount soldering. The ESP32 module is through hole.  Note that SIL female headers should be used if you want to use the 3d-printable case.  Additionally, without these, one of the mounting screws will be at best hidden under the module so cannot be used.  Onboard LEDs show status, so the 3mm LED can be considered optional.  The WiFi Reset button can also be considered optional since the UI has a reset option and the unit will self-reset into AP mode if it cannot connect to the stored WiFi network.  Finally, the MAX93857 module and speaker can be left unpopulated if you don't need audio.  I did not fit a SIL female header for this module since it's only 7 pins and access beneath is not needed.

# Parts List
| Designation    | Qty | Description                                            | Source                          |
|----------------|-----|--------------------------------------------------------|---------------------------------|
| U1             | 1   | 74LVC573 SOIC-20                                       | Mouser https://mou.sr/4tr7ZZp   |
| U2             | 1   | 74LVC245 SOIC-20                                       | Mouser https://mou.sr/4tAcMI4   |
| U3             | 1   | 74HCT245 SOIC-20                                       | Mouser https://mou.sr/49mxsd5   |
| U4             | 1   | 74HCT74 SOIC-14                                        | Mouser https://mou.sr/3X2E9yh   |
| U5             | 1   | ESP32 (30 pin) module                                  | Anchor Electronics or see below |
| U6 (opt)       | 1   | MAX93857 module                                        | Amazon https://a.co/d/05b7DkZF  |
| R1, R2         | 2   | 1K 0805 resistor                                       | Generic SMT                     |
| R3, R4, R5     | 3   | 4K7 0805 resistor                                      | Generic SMT                     |
| R6, R10        | 2   | 10K 0805 resistor                                      | Generic SMT                     |
| R7 (opt)       | 1   | 330R 0805 resistor                                     | Generic SMT                     |
| R8 or R9 (opt) | 1   | 100K or 0R 0805 resistor to set gain                   | Generic SMT                     |
| C1, C2, C3, C4 | 4   | 100nF 0805 ceramic capacitor                           | Generic SMT                     |
| C5 (opt)       | 1   | 220uF, 16V radial electrolytic capacitor (2.5mm pitch) | Generic THT                     |
| J1             | 1   | Centronics 36W female right angle                      | Anchor Electronics              |
| D1 (opt)       | 1   | Green LED, 3mm                                         | Anchor Electronics              |
| SW1 (opt)      | 1   | Right angle push button                                | Anchor Electronics              |
| - (opt)        | 1   | Loudspeaker (4R, 5W, 36mm dia, 40mm lug-lug for mount) | Anchor Electronics              |

Plus some 1x15 pin female headers for the ESP32 e.g. https://a.co/d/0hCp4vWm (you can pull out the pin at way 16 then snip down with cutters)
For parts marked 'Generic SMT' I use parts from the Adafruit 0805 Resistor/Capacitor book https://mou.sr/4jjQk0O
For parts marked 'Anchor Electronics' I source these locally from https://anchor-electronics.com/ , see https://anchor-electronics.com/price-list.pdf?x45372 

**Additional Notes:**
* R7 is only needed if you fit D1
* C5 is strictly only needed if you use the U6 audio module, but is probably a good idea to fit in any case
* Amazon https://a.co/d/0izFkrWu will probably work for U5 (seems to have the right pinout and USB C) but has not been tested and uses a different USB-serial interface
* NEVER FIT BOTH R8 AND R9 SIMULTANEOUSLY
* The centroncis connector J1 is TE Connectivity part 1-1734044-1 but is getting difficult to source in 1's (others may fit the same footprint)
* The loudspeaker can be any small type but these are the dimensions of the part to fit the 3d printed case

# Assembly
I strongly recommend soldering all of the surface mount parts (ICs, capacitors, resistors) in that order, first.  It will be at best very difficult to removed or reflow these once the large connector, J1 is in place.  I used rather large footprint SMT parts (SOIC and 0805) to make life as easy as possible.  I could have gone for through-hole everything but parts are getting harder to source and it would have been difficult to squeeze everything onto a 100x100mm board.  

Tips for the SMD parts:
* use plenty of flux
* secure opposite corners of an IC, check squareness and central-ness on pads, then drag solder the remaining pins
* check for shorts and if necessary use braid to remove excess solder
* repeat for all ICs
* tin one pad of a resistor/capacitor, then slide the part in and solder the other pad once you're happy with the placement
* repeat for all SMD resistors/capacitors
* clean off flux with alcohol, rinse with water
* double check everything including IC orientation

You can then proceed to add the through hole parts, the large connector being last.

When you're done with assembly, instructions on [flashing](https://github.com/croz-tech/lx80-printer-emulator/#flashing-the-prebuilt-firmware) the ESP-32 are on the main page.
