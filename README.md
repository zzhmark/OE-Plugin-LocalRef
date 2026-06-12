# Open Ephys Local Reference Plugin

This processor plugin applies local common referencing to each continuous data buffer in the Open Ephys GUI. It is modeled after the local-reference modes in SpikeInterface while following the Open Ephys processor-plugin pattern used by built-in common-reference filters.

## Inputs and behavior

* **Probe file**: optional JSON in the format written by [`probeinterface`](https://probeinterface.readthedocs.io/). The plugin reads `contact_positions` and, when present, `device_channel_indices`. If the field is left blank or the file cannot be parsed, channel `N` is assigned position `(N, 0)`.
* **Nearest-neighbor count**: the maximum number of closest valid channels used to compute each channel's local reference. Set this to `0` to use all channels that pass the annulus and impedance filters.
* **Annulus radii**: optional inner and outer radii in the same units as the probe file. If the outer radius is greater than zero, candidate reference channels must lie between the inner and outer radius. The nearest-neighbor count is then applied as a cap on that annulus.
* **Reference mechanism**: choose median or mean. Median is the default because it is more robust to outlier channels.
* **Impedance XML and threshold**: optional Open Ephys impedance XML. Channels with impedance magnitude above the threshold are excluded before reference neighborhoods are built, and high-impedance target channels are left unmodified.

All reference neighborhoods are precomputed whenever settings or channel counts change. During processing, the plugin copies each incoming block once and subtracts references computed from that immutable copy, preventing earlier channels in the block from contaminating later channel references.

## Building

1. Make sure the Open Ephys GUI repository is available next to this plugin, or set `GUI_BASE_DIR` to an existing GUI checkout. If `git clone` is unavailable, the helper script can download and extract GitHub's source zip archive. It tries the `zzhmark/plugin-GUI` fork first, then upstream Open Ephys by default:

```bash
python3 scripts/fetch_open_ephys_gui.py
# or explicitly choose the fork:
python3 scripts/fetch_open_ephys_gui.py --github-repo zzhmark/plugin-GUI
```

2. Configure with CMake.
3. Build the generated project or Makefile.

```bash
cmake -S . -B Build -DGUI_BASE_DIR=/path/to/plugin-GUI
cmake --build Build --config Release
```
