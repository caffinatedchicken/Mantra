# Research: Story Engine local transcription (M3)

## CPU engine selected

- whisper.cpp **v1.8.2**, upstream [tag](https://github.com/ggml-org/whisper.cpp/tree/v1.8.2), source tree `4979e04f5dcaccb36057e059bbaed8a2f5288315`. The unmodified CPU source subset is 101 files / 4,336,623 bytes; the upstream MIT licence is in `third_party/whisper.cpp/LICENSE`. ggml is 0.9.4. The upstream CPU sources include their original individual notices. No models, GPU backend implementations, bundled GPU runtime or downloader.
- `tools/build-hearing.py` compiles the explicit CPU source list with the existing Windows toolchain; a portable x86-64 baseline avoids requiring AVX. The native Linux development binary measured about 1.5 MB (not a Windows package measurement). It is a separately sandboxed executable, not linked to the playback engine.
- Why: offline CPU transcription, usable C API, timestamped segments, built-in learned VAD, supports English-only and multilingual models. No service or account required. The model weights are separate copyrighted works, not covered by the engine's MIT licence: users select their own legally usable compatible speech and VAD files. No particular weights are named or distributed.
- Maintenance: keep the exact version pinned; review upstream security and model-loading changes when updating, re-audit the included sources/licences, rerun the model-free tests and manual real-audio tests. A valid GGML magic is necessary but insufficient: both models must load successfully inside an AppContainer. GGUF is not supported by this pinned Whisper loader. Limit the speech model to 1.5 GiB, VAD to 64 MiB, worker committed memory to 4 GiB. If too large, fail rather than bypass isolation.

## GPU research only (no GPU build in M3)

**Vulkan first.** The pinned [upstream backend build](https://github.com/ggml-org/whisper.cpp/blob/v1.8.2/ggml/src/ggml-vulkan/CMakeLists.txt) consumes `ggml-vulkan.cpp`, headers and generated SPIR-V shaders, links Vulkan::Vulkan and uses `glslc` for shader generation at build time (targets Vulkan 1.3, tests optional extensions). The upstream Vulkan directory is 1,295,404 bytes of source before compilation. Proposed distribution inventory, pending an actual build and per-file audit:

| File/group | Licence / disposition |
|---|---|
| MANTRA worker and build integration | GPL-3.0-or-later |
| ggml Vulkan backend, headers, GLSL and generated shader code | upstream MIT; audit all individual notices in the selected backend before shipping |
| Vulkan headers / Vulkan C API bindings | [Khronos Vulkan-Headers](https://github.com/KhronosGroup/Vulkan-Headers/blob/main/LICENSE.md), MIT or Apache-2.0; include notices for the chosen revision |
| Vulkan loader | [Khronos Vulkan-Loader](https://github.com/KhronosGroup/Vulkan-Loader/blob/main/LICENSE.txt), Apache-2.0 with per-file notices. Prefer installed Windows driver loader (`vulkan-1.dll`), not a bundled loader. |
| glslc / shaderc compiler and SDK | build-time only; no SDK, compiler or validation layers in runtime package |
| NVIDIA/AMD/Intel driver and ICD | user-installed system driver; proprietary files are **not shipped** |

[NVIDIA's official Vulkan driver page](https://developer.nvidia.com/vulkan-driver) lists RTX 5070 / Blackwell among its Vulkan 1.4-supported GPUs. This is driver support, not a measured Whisper result. Check Vulkan 1.3 features/extensions and device selection on the owner's existing driver; test whether the zero-capability AppContainer can access the installed GPU driver without loosening network or filesystem protections. AMD and Intel support depends on their installed Vulkan driver and device features. Always retain CPU fallback. A Vulkan worker would probably add a few to tens of MB of compiled shader/backend code, but this is an estimate, **not** a package measurement. v1.8.2 does not provide an official Windows Vulkan archive to measure. Measure actual archive, executable imports and licences for every shipped file before approval.

**CUDA comparison.** [CUDA 12.8 release notes](https://docs.nvidia.com/cuda/archive/12.8.0/cuda-toolkit-release-notes/index.html) add native Blackwell compiler targets including SM_120; use at least 12.8 for an RTX 5070 native build, with its compatible installed NVIDIA driver. The engine's CUDA backend is MIT, but cuBLAS and cudart binaries are proprietary. The [CUDA SDK EULA](https://docs.nvidia.com/cuda/eula/index.html) permits redistribution of specified object-code components only subject to its terms; that is not an OSI licence or blanket GPLv3 compatibility. Do not bundle those libraries under MANTRA's open-source-only shipping policy without explicit review. System-library exceptions and separate aggregation are fact-specific and not assumed. [NVIDIA FAQ](https://developer.nvidia.com/cuda/faq) distinguishes the driver library from the redistributable runtime. For size context, [upstream v1.8.2 release assets](https://github.com/ggml-org/whisper.cpp/releases/tag/v1.8.2) list CPU Win64 ZIP 3,832,432 bytes, CUDA 11.8 ZIP 58,926,878 bytes and CUDA 12.4 ZIP 457,274,520 bytes; neither CUDA archive targets Blackwell natively. These are upstream archives, not MANTRA package estimates for CUDA 12.8. Exact 12.8 DLL inventory, redistribution terms and bytes require an actual selected toolkit/build audit.

Recommendation: keep M3 CPU-only. If real listening validates the sensor, investigate a separately approved Vulkan prototype and measure throughput, package size, power, sandbox compatibility and actual driver behaviour on the RTX 5070. No GPU backend or weights shipped by this change.

### Story Engine brain: llama.cpp (CPU only)

- Upstream: ggml-org/llama.cpp, v1.3.0
  (`f1abd29bce8675f9c57a8d970e8a520b37f87b2a`), MIT licence, see
  `third_party/llama.cpp/LICENSE` and `UPSTREAM.txt`.
- Vendored library/ggml CPU subset, approximately 13 MiB source on disk.
  Native Linux Release worker measured approximately 7.2 MiB; Windows
  executable size is to be measured from CI packaging. No models shipped.
- Maintained upstream project; pin the version, review security updates,
  licences and model/grammar API changes before bumping. Use the core CMake
  targets only, pinned source, CPU only, no common/tool/server/download
  targets, no GPU/RPC backends or runtime backend plugins. No new network
  code. CMake and the existing MinGW POSIX family are build-time tools only.
- Reason: native GGUF inference and GBNF output constraints with a local
  CPU implementation. Separate process in the existing zero-capability
  AppContainer; limited memory, restricted children, below-normal priority.
  CPU baseline build prioritises compatibility over SIMD speed. Real
  model format/size/licence selection and quality remain owner decisions.
