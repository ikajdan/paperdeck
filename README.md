# Paperdeck

A Zephyr-powered ePaper dashboard for Home Assistant, weather, calendar, and other glanceable home info.

## Build

Build the Zephyr app with:

```sh
ZEPHYR_WORKSPACE=/path/to/zephyrproject
PROJECT_DIR=/path/to/paperdeck

cd "$ZEPHYR_WORKSPACE"
PATH="$ZEPHYR_WORKSPACE/.venv/bin:$PATH" west build \
  -d build \
  -p always \
  -b xiao_esp32c3/esp32c3 \
  "$PROJECT_DIR" \
  -- -DUSER_CACHE_DIR=/tmp/zephyr-cache
```

## Flash

Flash:

```sh
ZEPHYR_WORKSPACE=/path/to/zephyrproject

PATH="$ZEPHYR_WORKSPACE/.venv/bin:$PATH" west flash \
  -d build
```

## Driver References

The UC8179 driver was built from the verified hardware behavior of this panel,
with command-sequence references from:

- Seeed Studio XIAO 7.5 inch ePaper Panel wiki
- Seeed_GFX UC8179 driver files
- GxEPD2 `GxEPD2_750_GDEY075T7`
- ESPHome `waveshare_epaper` model `7.50inv2`

Details are kept in [docs/reference.md](docs/reference.md).
