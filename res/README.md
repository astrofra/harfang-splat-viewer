# Building the InDesign guide

From the viewer repository, run the following command on macOS with Python 3 and Adobe InDesign installed.

```sh
python3 res/build.py
```

InDesign needs **Roboto** and **Roboto Condensed** in Light and Thin, plus **IBM Plex Mono Light** for code. The first run may prompt macOS to allow automation of InDesign. The default build uses the PNG files in [images](images) and needs no running viewer.

The script generates [guide.jsx](guide.jsx), asks InDesign to compose the landscape pages and publishes the [PDF](../documentation/HARFANG-Splat-Viewer.pdf) and the [editable document](HARFANG-Splat-Viewer.indd). **Save manual changes to a separate copy.** A rebuild replaces both outputs. The INDD embeds the images and keeps the text, paragraph styles, layers, links and bookmarks editable.

## Editing

- Change the English copy in [guide.json](guide.json). Backticks mark controls and command-line parameters. The PDF title uses the version from [CMake](../CMakeLists.txt). InDesign numbers the pages automatically, counting the cover as page 1 without displaying its number.
- The `training` array adds one page and bookmark per entry. Use `rows` for a reference table, `views` for an annotated figure or `job` for a complete JSON example. The `example_file` option imports an existing job from [examples](../examples). Keep the footer links in sync with the [agent guide](../documentation/HARFANG-Splat-Viewer.md).
- The Shell and JSON paragraph styles use IBM Plex Mono Light at 88% horizontal scale. The script applies the JSON style to training jobs and inside the shell’s `<<JSON` block. Its GREP rules color keys blue, strings teal and numbers, booleans and null plum. They update as you type. Apply the same paragraph style to new JSON examples in InDesign.
- Change the page geometry, type styles and PDF settings in [layout.jsxinc](layout.jsxinc). The 840 × 546 pt page matches the viewer window. The script checks fonts, image proportions and overset text before saving.
- Run `python3 res/build.py --jsx-only` to regenerate the ExtendScript without launching InDesign. To run it manually, use the Scripts panel with the original `guide.jsx` in this folder. It loads the adjacent layout and images.
- Run `python3 res/build.py --refresh-images` after rebuilding the [macOS viewer](../rebuild.sh). This requires a graphics session and ImageMagick. It captures the interface with `--smoke-reduce`, converts the framebuffer to RGB PNG and renders the three views with the same job printed on page 3. The lightweight build supports all the illustrations.

The quality figure uses a temporary one-camera COLMAP project. The generator runs `--train` in `evaluate` mode twice. It renders the original Houseplant at that pose, then uses the saved render as the reference for a 5,000-splat reduction. The second run supplies [the comparison](images/quality.png) and [the measured scores](images/quality.json). This isolates the effect of reduction in a single view. Assess training quality separately with held-out photographs.

The automated build uses a temporary folder under `build/tmp/pdfs/`. InDesign 2022 writes the value 250 into the [optional PDF font weight field](https://opensource.adobe.com/dc-acrobat-sdk-docs/pdfstandards/pdfreference1.6.pdf#page=449) for the installed Roboto Thin faces. The Python step omits that unsupported value without changing the embedded typefaces.

The sample is [Houseplant by Marcel Padilla](../assets/NOTICE.txt), licensed under [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). The cover shows a reduced capture. The three diagnostic views use the original.
