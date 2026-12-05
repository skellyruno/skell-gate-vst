# Offline Quick4 source recovery

If a local checkout cannot resolve github.com, do not keep retrying clone or download JUCE again. Use the **Quick4 offline source cache** workflow for the exact desired commit. Download its `SkellGlitch-Quick4-Source-<sha>` artifact using the connected GitHub account; extract the artifact ZIP, verify `sha256sum -c SHA256SUMS`, and compare the plugin/core SHAs in DEPENDENCIES with the intended build. Extract plugin.tar.gz and skellcore.tar.gz into a clean source workspace. Use the already verified JUCE 8.0.12 source from the latest SKELLY_QUICK4_OFFLINE_KIT and the matching offline platform development dependencies.

From the extracted workspace:
```sh
sha256sum -c SHA256SUMS
tar -xzf plugin.tar.gz
tar -xzf skellcore.tar.gz
bash plugin/tools/quick4-offline.sh /absolute/path/to/juce "$PWD/core" /absolute/path/to/build-quick4
```

The build directory can be reused across revisions, with stable source paths and pinned dependencies. The script explicitly disables CMake FetchContent downloads; absent prerequisites fail rather than silently falling back to the network. The native editor smoke test generates actual editor snapshots. This is not a mockup, and does not substitute for Windows VST3, pluginval or physical FL Studio validation. Source cache artifacts contain tracked repository files only, not private experimental DSP or untracked local material. Do not publish credentials or private research in source snapshots.
