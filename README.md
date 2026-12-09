# ELEC290_Group16_Cane
Team 16 - smart walking cane (ELEC 290, Queen's).

## Hardware
- Pi starter kit
  

## Layout
- `firmware/` - original Arduino sketches (kept for reference)
- `src/` - C++17 app for the Raspberry Pi 4 (see CLAUDE.md for the design)
- `tests/` - unit tests that run on any laptop

## Build (on the Pi)
```
sudo apt install cmake g++
cmake -B build && cmake --build build
ctest --test-dir build
sudo ./build/smartcane
```
Enable I2C first: `sudo raspi-config` → Interface Options → I2C.

## Workflow
1. `git pull`
2. `git switch -c feature/<task>`
3. Commit often, push, open a Pull Request
4. Never commit passwords. Use `secrets.h` (gitignored).
