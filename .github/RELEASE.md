## Renderer tools

The native OpenBHD client already includes its renderer. This package is for developers and players testing the separate bridge with the original Windows game.

### Installation

Use a separate test installation. Back up any existing graphics overrides before following the [renderer guide](https://github.com/OpenBHD/OpenBHD-Renderer#readme). Keep 32-bit bridge files out of the native 64-bit client directory.

### Reporting graphics issues

Include the GPU, driver, game version, resolution, map and a repeatable camera position. Compare the same scene without overrides.

### Verify the download

Compare the package with `SHA256SUMS`. To verify its GitHub provenance, replace `FILE` with the downloaded filename.

```sh
gh attestation verify FILE --repo OpenBHD/OpenBHD-Renderer
```
