# Third-party source notices

Ember EQ original project source in this snapshot is provided under GPL-3.0-only.
See LICENSE for the full GNU General Public License version 3.

## JUCE

- JUCE 7.0.12, upstream commit `4f43011b96eb0636104cb3e433894cda98243626`.
- Upstream: https://github.com/juce-framework/JUCE
- Dependency source is omitted from this lightweight ZIP; CMake fetches the exact upstream commit above.
- The GPLv3 licensing option is used for this project; permissively licensed
  modules and embedded third-party libraries retain their original notices.
- See upstream JUCE LICENSE.md and the license headers in the fetched modules.

## VST3 SDK

- Bundled within JUCE at `modules/juce_audio_processors/format_types/VST3_SDK`.
- The GPLv3 licensing option is used. Keep the SDK's LICENSE.txt files and
  embedded copyright notices with the source.
- VST is a trademark of Steinberg Media Technologies GmbH.

The lightweight archive retains the project GPLv3 license. Upstream notices remain in the dependency fetched by CMake. No FabFilter code,
logos, presets, or other proprietary assets are included.
