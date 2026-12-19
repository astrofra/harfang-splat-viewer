# Splat reduction and comparison

## Goal

Reduce the number of Gaussians and the size of a capture while judging the visual cost from the same viewpoint. The reference is the Gaussian Splat inspector in HARFANG Studio and the HARFANG fork of GaussSimplify distributed with assetc. The viewer works on individual local files. It never writes project metadata or edits the source.

The Studio reference is `EditGaussianSplatMeta` in `studio/core_plugins/gaussian_splat_support.cpp`. The process arguments and PLY layout follow `ReduceGaussianSplats` in HARFANG's `tools/gsplatc/cook.cpp`. The viewer implements these choices using the [public SDK](INTEGRATION_SDK.md) and the [packaged executable](../cmake/Reducer.cmake).

![The optimization inspector showing 50,000 splats and the measured HGS2 size](screenshots/houseplant-reduced.png)

## Inspector and workflow

1. Open a native HGS2 capture, a Gaussian binary PLY, a 32-byte SPLAT or a supported SPZ v2/v3 file. The bundled Houseplant sample works offline. Show the original filename, disk size, available count and spherical harmonics (SH) degree. A cooked HGS can contain fewer splats than its recorded source count. Use the available count for every budget and percentage.
2. In **Optimize**, drag **Keep** to set a percentage or type an exact **Max splats** value. The controls share one budget. Zero means all splats, as in Studio. Clamp the effective target to the range from one to the available count. Show the effective count before running.
3. Choose **GaussSimplify** (default) for appearance-aware merging or **Uniform** for a fast, deterministic subset in file order. Lower **SH degree** to discard higher bands and reduce view-dependent color data. The range ends at the original degree. Select **Quantized** for compact HGS2 storage or **Float32** for full precision. Quantization can change colors and geometry. Show exactly the encoded result in the preview.
4. **Optimize** starts an explicit job. Moving a slider never starts a subprocess. **Reset** restores all splats, GaussSimplify, the original SH degree and quantized storage. With all splats retained, skip the reducer and allow SH or storage conversion alone. Leave normalization, coordinates and orientation untouched.
5. Keep the viewport interactive during preparation, reduction and verification. Show the current phase, elapsed time and **Cancel**. Allow only one file operation at a time. A failed or canceled job keeps the last valid document and result. Only a successful open replaces the document. Errors identify the failed step and can be dismissed.
6. On success, select **Optimized**. Press **C** or use the toolbar to switch between **Original** and **Optimized** without reframing or changing projection, display mode, opacity or background. Keep the last applied method, SH degree, storage, actual count, percentage removed and HGS size visible when editing the next recipe. Label file sizes by format. Count reduction and byte savings can differ substantially, especially for compressed SPZ input.
7. **Export As...** saves the selected version as HGS2 or binary Gaussian PLY. HGS2 preserves the preview's encoding. PLY stores float attributes, including the retained SH coefficients and antialiasing comment. It does not preserve arbitrary original properties or HGS provenance. Display controls never bake into the file. Suggest a distinct name and protect the input. Verify the output before publishing a new file. Refuse existing destinations, including aliases of the source. Export never runs a second reduction.

The application UI and diagnostics use English. System file pickers follow the OS language. Use the existing graphite inspector, cyan primary actions, compact aligned fields and scrolling on short windows.

## Implementation boundary

- Keep the C++14 viewer linked only to the installed HARFANG C++ SDK and platform libraries. Build shaders and Houseplant with assetc as before. Package the installed toolchain's GaussSimplify executable, required OpenMP runtime and third-party notices. Studio, the engine source tree and project build tools are unnecessary at runtime.
- Use the public SDK CPU codecs for all four inputs. Stage raw inputs as float32 HGS2 in private temporary storage. Keep an immutable original and one completed result, each with a distinct lifetime and resource cache. Keep backing files available for lazy GPU reads. Respect the SDK limits and report rejected inputs without silently sampling them.
- Run CPU conversion, file I/O and the reducer outside the render loop. Publish completed captures and change scene resources on the main thread. Stop and reap the child on cancellation or shutdown. SDK codec calls can finish their current step before cancellation takes effect. Remove intermediates, failed results and obsolete previews.
- Follow the gsplatc cooking contract directly so native HGS2 files can use the same path as raw inputs. Write a private little-endian float PLY, invoke the packaged executable without a shell, and reimport via the SDK. Pass the target, retained SH degree, zero pruning threshold, appearance metric and coverage opacity mode. Reject invalid output, a count above budget or a mismatched SH degree. Restore antialiasing, normalization and source count from the original. Never silently substitute uniform sampling.
- For Uniform, select the center of each equal-sized interval of the original sequence. Keep all attributes of each selected Gaussian together. Retain the requested prefix of each splat's SH coefficients, recompute bounds and encode HGS2 with the SDK.
- Apply the selected storage before comparison so the HGS2 file exported from the result is the one the user inspected. This refines the earlier roadmap proposal to quantize only at export.

## Acceptance checks

| Scenario | Expected behavior |
| --- | --- |
| Houseplant, GaussSimplify, 50,000 | The packaged helper reduces 113,648 splats to 50,000 with SH0. The viewer shows about 56% removed and can switch back to 113,648 at the same camera pose. |
| Second run, Uniform, 75% | The result contains 85,236 splats from the original, even after the 50,000-splat run. |
| Zero, full or oversized budget | No reducer is launched. The displayed count stays unchanged. SH and storage conversion still work. |
| Saari or a known SH3 fixture | Verify retention at SH3 and truncation at a lower degree, antialiasing, normalization, provenance and finite bounds. |
| Damaged input, missing helper or cancellation | The original and last valid result remain usable. A new job can start after cleanup. |
| HGS and PLY export | Reopen both with the SDK. Check counts, SH, antialiasing and representative attributes. Protect the source and leave existing files intact on failure. |
| Relocated install | Import, reduce and render without the development toolchain, including from a path with spaces and non-ASCII characters. |

SPZ and SPLAT encoding, transform editing, batch jobs and video recording remain separate work.
