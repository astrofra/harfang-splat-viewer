# Live H.264 recording with FFmpeg

**Status** · Proposed interactive feature. Version 0.4.0 can render [offline video from a JSON camera path](RENDER_JOBS.md). The batch encoder uses blocking writes to preserve every frame. Live recording still needs real-time scheduling, a bounded queue and interactive controls.

The user presses **Record**, navigates through a Gaussian splat in real time, then presses **Stop** to save an MP4. The video follows the actual camera, including inertia, gentle stops and the time spent looking at a detail. The first release writes a local, silent H.264 video. Audio, network broadcasting and offline camera paths are out of scope.

## What goes into the file

| Setting | Initial behavior |
| --- | --- |
| Picture | Gaussian viewport only. Include the selected background, opacity and camera motion. Exclude menus, cursor, capture indicator, dialogs, inspector and desktop. |
| Format | MP4, H.264 via `libx264`, progressive 8-bit `yuv420p`, square pixels. |
| Size | Default 1920 × 1080. Offer 1280 × 720 for slower machines. Both have a 16∶9 frame. |
| Cadence | 30 fps at constant frame rate. Duration follows elapsed time even if rendering slows down. |
| Encoding | CRF 18, `veryfast` preset, limited-range BT.709 matrix and primaries, sRGB transfer. |
| Destination | A new local `.mp4` chosen in a native save dialog. Suggest `<capture>-<local-date>-<time>.mp4`. |

## Interaction

1. Enable **File → Record Video…** and the **Record** toolbar button when a valid capture is rendering in Gaussian mode. Show a short explanation when recording is unavailable. Use **Ctrl/Cmd+Shift+R** for start and stop. Consume the shortcut before handling **R** for reset.
2. Show the destination, resolution, frame rate and a live preview of the recording frame. Fit the full 16∶9 image inside the viewport with bars as needed. Keep the current camera pose and vertical field of view. Allow reframing before **Start Recording**. Canceling restores the regular viewport.
3. During recording, show a red **REC** indicator, elapsed time, dropped capture opportunities and repeated output frames outside the video. Allow orbit, pan, zoom, **Inertia**, **Frame All**, **Reset View**, opacity and background changes. Disable document replacement, optimization, export and display mode changes until the encoder finishes.
4. **Stop Recording** freezes the end time immediately. Show **Finalizing…** while draining the pipe and writing the MP4 index. On success, show duration, file size and **Reveal in Finder** or **Show in Explorer**. Restore normal viewport sizing.
5. On close, offer **Stop and Save**, **Discard Recording** or **Keep Recording**. Losing focus stops camera motion. While minimized, repeat the last frame against the same monotonic clock. The encoder must continue independently of the render loop. A renderer or device failure ends the take with a visible error.

## Rendering and readback

```text
Camera + scene → Forward rendering at the output size → color texture
                                                      ├─ fitted preview → ImGui → window
                                                      └─ asynchronous GPU copy → bounded CPU queue
                                                           → constant-rate writer → FFmpeg stdin → temporary MP4
```

- Keep the C++14 viewer linked to the published SDK. Use the existing Gaussian overload of `hg::SubmitSceneToPipeline` with its framebuffer argument, a zero-origin rectangle and the output aspect ratio. Render the scene once per displayed frame. Use a single-sample color attachment and depth buffer. Keep the existing display-referred output (`linear_output = false`).
- Use `hg::CreateFrameBuffer`, `hg::GetColorTexture` and the SDK's `ImGui::AddImage` overload for the preview. Map gestures and framing to the fitted image rectangle. Ignore pointer input on the bars. Window resizes, display scaling and inspector visibility affect only the preview rectangle. Submit ImGui after the scene and copy views. Call `bgfx::frame()` once per display frame.
- Check texture format support, `BGFX_CAPS_TEXTURE_BLIT` and `BGFX_CAPS_TEXTURE_READ_BACK` before recording. Use three readback textures with `BGFX_TEXTURE_BLIT_DST | BGFX_TEXTURE_READ_BACK`. Submit `bgfx::blit` in the next free view, then `bgfx::readTexture` into dedicated storage. Keep the buffer and handle alive until the returned frame number is reached, including on cancellation. Never wait for a readback on the UI thread.
- Each slot carries the source frame's monotonic timestamp and recording generation. Convert completed frames to tightly packed, top-down BGRA8, exactly `width × height × 4` bytes. Check row orientation, channel order, stride and alpha with an asymmetric color chart on Metal and Direct3D 11. The recorded background must be opaque. Release GPU resources on the render thread.

## Timing and backpressure

Use the first successfully captured frame as time zero. Measure elapsed time with a monotonic clock, independently of the viewer's clamped simulation delta. Timestamp at rendering, before GPU readback. A fixed-size queue holds at most three completed frames plus the writer's current frame. The raw CPU buffer budget at 1080p is about 55.4 MiB for seven frames, including three in-flight readbacks.

For output frame `k`, select the newest completed capture with timestamp at or before `k / 30` seconds. Allow a short readback delay of up to two output intervals. Discard older superseded captures. If no newer sample is ready, repeat the last image. If no slot is free, skip that capture opportunity and keep navigating. With a 15 fps renderer, a ten-second take should still contain 300 output frames.

At stop time `T`, write exactly `max(1, ceil(30 × T))` frames, using integer time units. Drain eligible pending frames within the same bounded delay. Discard callbacks from previous generations. If the writer falls more than two seconds behind, or the child stops responding, abort with **Encoder too slow** and suggest 720p. Use a separate watchdog that can interrupt a blocked pipe write. Keep memory bounded through slow disks, stalls and cancellation.

## FFmpeg process contract

Resolve a user-configured executable or a trusted installation of FFmpeg and its companion `ffprobe` before enabling **Start Recording**. Run a small encode and probe once per executable version to verify `libx264`, filters and MP4 support. Report a missing encoder separately from a missing executable. Keep the tools external for the first implementation. Bundling FFmpeg would require a distribution and licensing review.

Pass an argument array directly to the child process. The following shell function illustrates the exact 1080p input and output contract for the manual test below. Supply a unique path that does not yet exist in the destination directory.

```sh
encode_viewer_bgra() {
  ffmpeg -hide_banner -loglevel error -nostdin -n \
    -f rawvideo -pixel_format bgra -video_size 1920x1080 -framerate 30 -i pipe:0 -an \
    -vf 'scale=in_range=full:out_range=tv:out_color_matrix=bt709,format=yuv420p,setparams=range=limited:color_primaries=bt709:color_trc=iec61966-2-1:colorspace=bt709' \
    -c:v libx264 -preset veryfast -crf 18 -movflags +faststart -f mp4 "$1"
}
```

The [rawvideo demuxer](https://ffmpeg.org/ffmpeg-formats.html#rawvideo) needs explicit geometry, pixel layout and cadence. Feed binary frames through [pipe:0](https://ffmpeg.org/ffmpeg-protocols.html#pipe). The [scale and setparams filters](https://ffmpeg.org/ffmpeg-filters.html#setparams) convert the matrix and range, then label the output. The [libx264 encoder](https://ffmpeg.org/ffmpeg-codecs.html#libx264_002c-libx264rgb) writes to a seekable MP4 so [faststart](https://ffmpeg.org/ffmpeg-formats.html#MOV_002fMPEG_002d4_002fISOMBFF-muxers) can move the index to the front.

Use `posix_spawn` with file actions on macOS and `CreateProcessW` with explicit inherited pipe handles and correctly quoted Unicode arguments on Windows. Close unused pipe ends immediately. Handle short writes, interrupted writes, broken pipes and early exits. Drain stderr concurrently into a bounded diagnostic buffer. Never invoke a shell with a filename.

On stop, close stdin to signal EOF, wait for a successful exit, then check the video stream, dimensions, cadence and duration with `ffprobe`. Publish by an atomic same-directory rename after confirming any overwrite. Fail safely if the destination changes before publication. Preserve existing files on every failure. On discard, terminate and reap the child, then remove only this session's temporary output. If encoding succeeded but publication failed, retain the completed temporary file and offer **Save As…**.

## Verification

**Pipe test on macOS ARM64, December 19, 2026.** FFmpeg 7.1.1 encoded 60 synthetic BGRA frames at 1920 × 1080. `ffprobe` reported a single H.264 video stream, 30/1 fps, 2.000 seconds, `yuv420p`, TV range, BT.709 matrix and primaries, and `iec61966-2-1` transfer. A complete decode passed. Reproduce the input by piping the first command into the encoder above, then inspect the resulting file.

```sh
temporary_mp4="$(mktemp -d)/Live test été.mp4"
ffmpeg -v error -f lavfi -i testsrc2=size=1920x1080:rate=30 -frames:v 60 -pix_fmt bgra -f rawvideo pipe:1 | \
  encode_viewer_bgra "$temporary_mp4"
ffprobe -v error -count_frames -show_streams -of json "$temporary_mp4"
ffmpeg -v error -xerror -i "$temporary_mp4" -f null -
```

**Viewer acceptance tests**

- Record ten seconds of Houseplant with inertia on and off, then record one minute with a larger SH3 capture. Compare the first, middle and last frames against the preview. Check orientation, colors, opacity, motion and absence of UI.
- Force 15, 30 and 90 fps rendering, resize, hide the inspector and minimize. Check a constant 30 fps stream, unchanged output size and duration within one frame. Confirm the application stays interactive and queue depth remains bounded.
- Test missing FFmpeg, missing `libx264`, a stalled child, a full disk, a destination with spaces and accents, overwrite refusal, cancellation and repeated starts. Verify existing files survive, all children exit and no GPU buffers remain in use.
