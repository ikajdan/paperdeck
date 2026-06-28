# Paperdeck

A Zephyr-powered ePaper dashboard for Home Assistant, weather, calendar, and other glanceable home info.

## Build

```sh
cd /path/to/zephyrproject

west build \
  -d build/paperdeck \
  -b xiao_esp32c3/esp32c3 \
  paperdeck \
  -- -DUSER_CACHE_DIR=/tmp/zephyr-cache \
     -DEXTRA_CONF_FILE=paperdeck/prj.local.conf
```

## Flash

```sh
cd /path/to/zephyrproject

west flash -d build/paperdeck
```

## Device References

- Product name: XIAO 7.5 inch ePaper Panel
- MCU: Seeed Studio XIAO ESP32-C3
- Wiki: https://wiki.seeedstudio.com/xiao_075inch_epaper_panel/

## Display Panel Specifications

Datasheet: https://files.seeedstudio.com/wiki/Other_Display/750-epaper/7.5_inch_Monochrome_ePaper_Display_Datasheet.pdf

| Parameter              | Details                          |
| ---------------------- | -------------------------------- |
| Driver IC              | UC8179                           |
| Type                   | Dot Matrix                       |
| Size                   | 7.5 inch                         |
| Active Area (mm)       | 163.2 x 97.72                    |
| Resolution             | 800 x 480 pixels                 |
| Pixel Pitch (mm)       | 0.204 x 0.204                    |
| Display Color          | Black, White                     |
| Max Grayscale          | 4                                |
| Interface              | SPI                              |
| Connector              | 24 Pin FPC, 0.5mm Pitch          |
| Viewing Angle          | >170°                            |
| Operating Voltage      | 3.3V                             |
| Operating Temperature  | 0-50°C                           |
| Power Consumption      | 26.4mW (typ.)                    |
| Standby Consumption    | 0.0165mW                         |
| Outline Dimension (mm) | 170.2 x 111.2 x 1.25             |
| Weight (g)             | 3.2                              |

## Driver References

The UC8179 driver was built using the following references:

- Seeed_GFX UC8179 driver files: https://github.com/Seeed-Studio/Seeed_GFX
- GxEPD2 `GxEPD2_750_GDEY075T7`: https://github.com/ZinggJM/GxEPD2
- ESPHome `waveshare_epaper`: Model 7.50inv2

## Pinout

| Function      | Pin    | Notes                              |
| ------------- | -----: | ---------------------------------- |
| SPI SCK / CLK | GPIO8  | Hardware SPI SCK on XIAO ESP32-C3  |
| SPI MOSI      | GPIO10 | Hardware SPI MOSI on XIAO ESP32-C3 |
| SPI MISO      | GPIO9  | Not used by the ePaper examples    |
| Display CS    | GPIO3  | Chip select                        |
| Display DC    | GPIO5  | Data/command select                |
| Display BUSY  | GPIO4  | ESPHome marks this as inverted     |
| Display RESET | GPIO2  | Display reset                      |

## License

Font: https://www.dafont.com/modenine.font
Icons: https://lucide.dev/icons/categories#weather
