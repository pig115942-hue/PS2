# HARVEST & HAVOC (PlayStation 2)

An infinite PlayStation 2 farming, commodity trading, and economic simulation written in C for **PS2SDK** and **gsKit**.

> **Build status note:** This workspace runs on Windows without `ps2dev`/`PS2SDK`, `mkisofs`, or `chdman` installed. The project is **source-complete** and structured for PS2SDK compilation, ISO packaging, and CHD conversion, but has **not** been compiled or hardware-tested in this environment.

## Project Structure

- `SYSTEM.CNF` — PlayStation 2 disc boot configuration (`cdrom0:\HARVEST.ELF;1`).
- `Makefile` — PS2SDK build script targeting `HARVEST.ELF`, plus `iso` and `chd` targets.
- `scripts/build_chd.sh` — End-to-end build script (ELF → ISO → CHD).
- `src/types.h` — Core types, enums, constants, and save structures.
- `src/data_tables.c` — 20 crops, 32 world events, 20 named NPCs, and 16 world locations.
- `src/economy.h` / `src/economy.c` — Supply/demand commodity market, 30-day price history, world events, regional trading, storage spoilage, contracts, and the **Harvest Index** mystery indicator.
- `src/farm.h` / `src/farm.c` — Farm grid with tilling, watering, fertilizing, weeding, irrigation, greenhouses, crop rotation, soil fertility, diseases, and quality levels.
- `src/npc.h` / `src/npc.c` — Autonomous NPC farmers reacting to market prices and disasters, expanding, going into debt, retiring, and being replaced across generations.
- `src/gfx.h` / `src/gfx.c` — PS2 Graphics Synthesizer (`gsKit`/`dmaKit`) renderer with low-poly 3D projection, fog, day/night/seasonal lighting, weather particles, HUD, and price history graphs.
- `src/input.h` / `src/input.c` — DualShock 2 (`libpad`) polling with pressed/held states.
- `src/save.h` / `src/save.c` — PS2 Memory Card (`libmc`) save/load with checksum validation.
- `src/main.c` — Boot sequence, state machine (Boot, Title, Main Menu, Playing, Market UI, Pause, Inventory, NPC Dialogue), and 30 FPS game loop.

## Building the ELF, ISO, and CHD

1. Install the PS2SDK toolchain (e.g., via WSL2/Linux or Docker `ps2dev/ps2dev`):
   - `ps2toolchain`
   - `ps2sdk`
   - `gsKit`
   - `cdrtools` (`mkisofs` or `genisoimage`)
   - `mame-tools` (`chdman`)
2. Set environment variables:
   ```bash
   export PS2DEV=/usr/local/ps2dev
   export PS2SDK=$PS2DEV/ps2sdk
   export GSKIT=$PS2DEV/gsKit
   export PATH=$PATH:$PS2DEV/bin:$PS2DEV/ee/bin:$PS2DEV/iop/bin:$PS2DEV/dvp/bin:$PS2SDK/bin
   ```
3. Run:
   ```bash
   chmod +x scripts/build_chd.sh
   ./scripts/build_chd.sh
   ```
4. Test `HARVEST_HAVOC.chd` (or `HARVEST_HAVOC.iso`) in **PCSX2** or on real PS2 hardware via OPL.

## Controls (DualShock 2)

- **D-Pad / Left Stick:** Move farmer / navigate menus
- **Cross (X):** Use tool / confirm / interact
- **Square:** Cycle tool (Hoe, Seeds, Watering Can, Fertilizer, Sickle, Harvest)
- **Triangle:** Open/close Commodity Market & Harvest Index UI
- **Circle:** Cancel / cycle seed selection
- **L1 / R1:** Switch market crop or region
- **Start:** Pause menu (Save / Load / Resume / Quit to Title)
- **Select:** Advance day (sleep)
