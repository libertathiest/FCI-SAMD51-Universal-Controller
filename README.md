# FCI SAMD51 Universal Controller

[![From a Wire Box to a Universal Controller: original FS10 interface kit beside the working Rev A handheld](images/fs10-to-samd51.png)](images/fs10-to-samd51.png)

**Rev A** &nbsp; / &nbsp; Handheld flow instrumentation &nbsp; / &nbsp; Microchip ATSAMD51G19A

[**Schematic PDF**](kicad/Samd51-schematic/FCI-SAMD51-Universal-Controller.pdf) · [**Bill of materials**](kicad/production/bom.csv) · [**PCB**](kicad/FCI-SAMD51-Universal-Controller.kicad_pcb) · [**Firmware**](#firmware) · [**Photos & CAD**](#photos-and-enclosure) · [**User manual**](docs/ST51-controller-manual.pdf)

<table>
<tr>
<td width="42%" valign="top">
<a href="images/alien-math-reva.webp"><img width="420" src="images/alien-math-reva.webp" alt="Working Rev A handheld displaying Alien Math on the bench"></a>
</td>
<td width="58%" valign="top">

### Take the meter settings back to the shop

Connect the handheld to a flow meter, turn the dial to review its settings and save a snapshot. Back at the laptop, plug in USB and copy the CSV file from the controller.

**On the bench** · The purple alien is a graphics test. The controller draws it from equations and reports how much time the CPU spends waiting for the display.

[**Explore the controller code →**](firmware/controller/src)

<a href="assets/FCI-Universal-Controller-board.png"><img width="410" src="assets/FCI-Universal-Controller-board.png" alt="Component side of the controller board in an early PCB render"></a>

</td>
</tr>
</table>

| Processor | Memory | Display | Interfaces |
|---|---|---|---|
| 120 MHz Cortex-M4F | 512 KiB flash · 192 KiB SRAM | 320 × 240 SPI TFT | RS-232 · RS-485 · USB |

## Electronics and parts

[![Rev A circuit diagram. Open the PDF to zoom in.](images/schematic-reva.png)](kicad/Samd51-schematic/FCI-SAMD51-Universal-Controller.pdf)

**[Open the full schematic PDF](kicad/Samd51-schematic/FCI-SAMD51-Universal-Controller.pdf)** · Rev A · August 13, 2026

| Task | Files |
|---|---|
| Edit in KiCad 10 | [Project](kicad/FCI-SAMD51-Universal-Controller.kicad_pro) · [Schematic](kicad/FCI-SAMD51-Universal-Controller.kicad_sch) · [Board layout](kicad/FCI-SAMD51-Universal-Controller.kicad_pcb) · [Project folder](kicad/) |
| Trace an I/O signal | [MCU pin map](docs/pinout/mcu-pin-map.md) · [Netlist](kicad/production/netlist.ipc) |
| Source parts | [Production BOM](kicad/production/bom.csv) · [Through-hole shopping list](manufacturing/bom/DigiKey-THT-shopping-list.csv) |
| Inspect fabrication files | [Gerbers and drills](kicad/production/FCI-SAMD51-Universal-Controller_A.zip) · [Placement CSV](kicad/production/positions.csv) · [Designators](kicad/production/designators.csv) |
| Compare assembly exports | [JLCPCB BOM v3](kicad/jlcpcb/production_files/BOM-FCI-SAMD51-Universal-Controller-v3.csv) · [All BOM and placement versions](kicad/jlcpcb/production_files/) |

The production BOM and JLCPCB lists contain different sets of parts. Check reference designators against the selected board and placement file before ordering.

<details>
<summary>MCU ordering code and footprint</summary>

- Microchip `ATSAMD51G19A-MU`
- JLCPCB/LCSC part `C1337776`
- 48-pin 7 x 7 mm VQFN with 0.50 mm contact pitch and 5.15 mm exposed pad
- KiCad footprint: `Package_DFN_QFN:VQFN-48-1EP_7x7mm_P0.5mm_EP5.15x5.15mm`

</details>

## Firmware

| Rev A build | Choose it for | Download and source |
|---|---|---|
| **SN0005 · ST7789** | J7 display with fixed ST7789 driver and live performance monitor | [UF2 release](https://github.com/libertathiest/FCI-SAMD51-Universal-Controller/releases/tag/reva-sn0005-st7789) · [Source](firmware/controller/src/) |
| **Alien Math · SPI experiment** | Pipelined rendering and selectable 60, 50 and 24 MHz SPI clocks | [Experimental UF2](https://github.com/libertathiest/FCI-SAMD51-Universal-Controller/releases/tag/reva-alien-spi60) · [Renderer source](https://github.com/libertathiest/FCI-SAMD51-Universal-Controller/blob/reva-alien-spi60/firmware/controller/src/app_alien.cpp) |

**Install on Rev A with FCIBOOT** · Back up saved records. Double-tap RESET, then copy the matching UF2 onto the FCIBOOT drive. Each image replaces the complete application at offset `0x4000`.

<details>
<summary>Build from source with PlatformIO</summary>

From the repository root, choose one pair of commands in a clean checkout.

```sh
# SN0005 with ST7789
git switch --detach reva-sn0005-st7789
pio run -d firmware/controller -e fci_uc_st7789

# SPI experiment
git switch --detach reva-alien-spi60
pio run -d firmware/controller -e fci_uc
```

The experimental app requests 60 MHz at startup. Long-press to cycle through 50, 24 and 60 MHz. Check panel compatibility first. The readout comes from clock settings.

[Build configuration](firmware/controller/platformio.ini) · [UF2 converter](firmware/controller/tools/make_uf2.py) · [Bootloader](firmware/bootloader/)

</details>

## Photos and enclosure

| [Working prototype](images/alien-math-reva.webp) | [Enclosure assembly animation](assets/handheld-assembly.gif) |
|:---:|:---:|
| <img src="images/alien-math-reva.webp" height="270" alt="Handheld showing 15.7 FPS on the bench"> | <img src="assets/handheld-assembly.gif" width="445" alt="Exploded assembly of the early enclosure design"> |
| Live display · 15.7 FPS · zero DMA errors | Early mechanical concept |

| [Front panel concept](assets/handheld-render-closeup.png) | [Connector concept](assets/handheld-render-connectors.png) |
|---|---|
| ![Early enclosure with rotary control](assets/handheld-render-closeup.png) | ![Connector end of the early enclosure](assets/handheld-render-connectors.png) |

[**FreeCAD model**](FCI-controller/mechanical/enclosure-handheld/FCI-Handheld.FCStd) · [**Board STEP**](FCI-controller/mechanical/enclosure-handheld/FCI-SAMD51-Universal-Controller.step) · [**Shells for printing**](FCI-controller/mechanical/enclosure-handheld/FCI-Handheld-Shells-Black-PLA.3mf) · [**All enclosure files**](FCI-controller/mechanical/enclosure-handheld/) · [**Front label PDF**](assets/FCI_SAMD51_front_label_print.pdf)

## Field service

<img align="right" width="250" src="assets/st51-z-setup.gif" alt="ST51 flow setup menu walkthrough">

**ST51** · [Controller manual](docs/ST51-controller-manual.pdf) · [Menu walkthrough](assets/st51-z-setup.gif)

**FS10** · [Monitor and settings code](firmware/controller/src/app_fs10.cpp)

**ST80** · [Modbus guide](docs/modbus-st80-summary.pdf) · [RS-485 files](firmware/controller/RS485/)

**HART** · [Bench development files](firmware/controller/HART/)

<br clear="all">

---

[Rev B design notes](docs/design-notes/rev-B-changes.md) · [Engineering documents](docs/) · [Other applications](bioresonator/) · [Historical designs](archive/)
