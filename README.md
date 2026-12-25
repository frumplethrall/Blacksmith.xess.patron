# Blacksmith Intel XeSS Patron (`frumplethrall/Blacksmith.xess.patron`)

[![Latest Release](https://img.shields.io/github/v/release/frumplethrall/Blacksmith.xess.patron?display_name=tag&label=Release)](https://github.com/frumplethrall/Blacksmith.xess.patron/releases/latest)

**Blacksmith Intel XeSS Patron (`xess.patron`)** translates Intel XeSS (`libxess.dll`) and XeSS Frame Generation (`libxess_fg.dll`) calls directly onto Apple Silicon **MetalFX** temporal upscaling and frame interpolation through [Blacksmith Forge](https://github.com/frumplethrall/Blacksmith.forge).

Built strictly against the [Blacksmith SDK](https://github.com/frumplethrall/Blacksmith.sdk) as a clean-room ABI translation layer, `xess.patron` bundles ARM64EC and x64 `libxess.dll` and `libxess_fg.dll` Wine guest shims that stage atomically into a game prefix at launch and unwind cleanly on exit.

- **Capabilities Provided:** `polish.xess`, `guest.rpc.xess`
- **Dependencies:** Standalone (requires no other Patron)
- **License:** [MIT License](LICENSE)

---

## How It Works

```mermaid
flowchart LR
    Game["Windows Game with Intel XeSS\n(libxess.dll · libxess_fg.dll)"]
    Ing["Shopkeep Ingress\n(Guest XeSS Channel & Vulkan Interop)"]
    XeSS["xess.patron (MH_BUNDLE)\nQuality & Jitter Normalization"]
    Forge["Blacksmith Forge\nCore Polish Config & Anvil GPU Timeline"]
    MFX["Apple Silicon MetalFX\n(Temporal Upscaling & Frame Interpolation)"]

    Game --> Ing
    Ing --> XeSS
    XeSS --> Forge
    Forge --> MFX
```

- **Timeline-Locked Execution:** Configures MetalFX scalers through Forge's polish doorway and schedules every upscale and frame-interpolation pass onto Anvil's GPU timeline so resource barriers stay synchronized with surrounding render passes.
- **Atomic Prefix Staging:** Stages both `libxess.dll` and `libxess_fg.dll` into the game prefix automatically at launch and restores any original files cleanly on exit.
- **Clean-Room Implementation:** Contains zero Intel XeSS SDK source code or binaries—implementing only the public guest C ABI boundary over Blacksmith's Wine Patron bridge.

---

## Installation & Build

- **Blacksmith App:** Install and update `xess.patron` from the **Patrons** tab in [Blacksmith.app](https://github.com/frumplethrall/Blacksmith). Blacksmith verifies the release archive against [`blacksmith-source.json`](blacksmith-source.json) before installing into `~/Library/Application Support/Blacksmith/Patrons/`.
- **Building from Source:** Requires Apple Silicon macOS, an installed [Blacksmith SDK](https://github.com/frumplethrall/Blacksmith.sdk), and `llvm-mingw` for the guest PE shims:
  ```sh
  make          # Build signed xess.patron (MH_BUNDLE + Wine PE shims)
  make audit    # Verify bundle structure, single export, PE shims, and codesign
  make test     # Run XeSS to MetalFX GPU tests (MTL_DEBUG_LAYER=1)
  make install  # Install into ~/Library/Application Support/Blacksmith/Patrons/
  ```

---

## Licensing

- **Blacksmith Intel XeSS Patron (`frumplethrall/Blacksmith.xess.patron`):** [MIT License](LICENSE). Clean-room ABI translation shim bundling zero Intel XeSS SDK source code or binaries. Intel and XeSS are trademarks of Intel Corporation; this project is independent and unaffiliated.
