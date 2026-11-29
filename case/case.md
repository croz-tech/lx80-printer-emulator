# 3D Printable Enclosure for the LX80 Emulator
This is a 3d printable enclosure for the LX80 emulator.  Can be easily printed in PLA or PETG.  The enclosure is in two pieces, a base with holes for the centronics connector, the USB-C connector, the reset push button and a window for observing the LED indicators.
The lid is press-fit but can be removed by squeezing the sides and using a spudger or similar at the front/rear edge to release the keys.  The text is a separate .STL file (Lid with speaker ring text.stl). This and the lid itself (Lid with speaker ring_fixed.stl) should be loaded as a pair for a multi-color print.
The file light pipe.stl should be printed separately in translucent filament and press-fits into the window area.

## Parts
Aside from PLA or PETG in two colors + clear you will need 6x off, 3mm x 6mm long, self tapping screws e.g from https://a.co/d/0iuxC93j

## General workflow
The enclosure itself is created using https://easyenclosure.org/ The file you want to load into that tool is enclosure.json
However the generated .STL files contained some errors when loading into Bambu Studio, so you can use https://www.formware.co/onlinestlrepair to fix them.
The enclosure tool cannot generate the gasket ring for the speaker I was using or the text, so this was done in https://www.tinkercad.com/ , the .STL files saved then repaired once more.
If you are using Bambu Studio then load the .3MF files directly.  If not then note that the enclosure base has a large overhanging section for the centronics connector, so I added supports there.  All other slicer settings were standard for all prints.

## Notes
1. I used a light pipe/window so did not fit the status LED on the PCB
2. I used a small rectangular pushbutton -if you use a circular one with a long stem you may need a larger front hole for the WiFi reset

## Description of files
|  Files                                            | Description                                         |
|---------------------------------------------------|-----------------------------------------------------|
| enclosure.json                                    | Main enclosure file for easyenclosure               |
| enclosure-base.stl, enclosure-lid.stl             | Exports from easyenclosure                          |
| enclosure-base_fixed.stl, enclosure-lid_fixed.stl | Exports after fixing in onlinestlrepair             |
| Lid with speaker ring_fixed.stl                   | Lid after adding seal ring and text negative        |
| Lid with speaker ring text.stl                    | Text positive for alternative color                 |
| light pipe.stl                                    | Window for observing on board LEDs                  |
| base.m3f, lid.m3f, light pipe.m3f                 | Project files for loading directly into BambuStudio |

## Assembly
Insert the PCB into the enclosure base with connector J1 through the main hole, and the button (if fitted) accessible through the opposite hole. Secure the PCB down with 4x self-tapping screws.  Plug in the ESP-32 module so the USB connector is accessible through the side hole (ensure the headers are not offset). Screw the loudspeaker to the inside of the lid using 2x self-tapping screws.  Wire the loudspeaker to the audio module screw terminals using a short length of wire (it's mono so the polarity is unimportant).  Clip the lid into place (can be removed by squeezing the sides and using a plastic spudger front/rear to release)
