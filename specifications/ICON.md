# HARFANG Splat Viewer app icon

## Selected artwork · Version 4, blue owl eye

[1024 × 1024 PNG](../packaging/icon/harfang-splat-viewer-v4-1024.png) · A single owl eye fills a midnight-blue macOS tile with transparent outer margins. Radial Gaussian splats form the iris, with larger blue splats tracing the brow.

The built-in image generation tool created this proposal from the prompt below. The PNG was exported at 1024 × 1024 and checked at 128, 64 and 32 pixels.

### Platform resources

- **macOS** — CMake runs [MakeMacIcon.cmake](../cmake/MakeMacIcon.cmake) to generate the ten standard and Retina representations from the selected PNG. The app bundles `harfang-splat-viewer.icns` in `Contents/Resources`. The installation test reads `CFBundleIconFile` from the installed plist and checks all ten sizes.
- **Windows** — The [resource script](../packaging/windows/viewer.rc) embeds the [multi-resolution ICO](../packaging/icon/harfang-splat-viewer.ico) as `GLFW_ICON`. This is the resource name the SDK's GLFW backend loads for its window class. The Windows build consumes the ICO directly.

To refresh the Windows resource after an artwork change, run ImageMagick from the repository root.

```sh
magick packaging/icon/harfang-splat-viewer-v4-1024.png \
  -define icon:auto-resize=256,128,64,48,40,32,24,20,16 packaging/icon/harfang-splat-viewer.ico
```

### Version 4 prompt

Create one exquisitely simple premium macOS app icon. A single blue OWL EYE, viewed from the front in extreme close-up, constructed from luminous anisotropic Gaussian splats. This is a new symbol. No whole owl, no second eye, no face, no beak, no letters, no text. Square 1024 × 1024 transparent PNG. The macOS template is a deep midnight-navy continuous-corner rounded square, centered, approximately 82% of canvas width, with equal transparent padding on all four sides. The tile has a smooth, very subtle blue-black depth gradient and a fine restrained highlight on the upper edge.

The sole focal point: a huge, mesmerizing, almost circular deep cobalt and electric-blue owl iris around a very dark perfectly round pupil, with one small icy blue elliptical glint at ten o’clock. A single strongly sloping arc of soft blue feather-like splats sweeps over the top of the eye, slightly hooding it to give it the characteristic intense, watchful expression of an owl. A thinner crescent of splats hugs the bottom of the eye. Keep the eye centered, bold, legible at 32 pixels, with plenty of calm navy space around the silhouette.

Make the Gaussian splatting technique visually unmistakable. The iris is a radial wreath of a few dozen individually readable, overlapping soft elongated ellipses like luminous petals, each with a dense vivid blue center and feathered transparent edges. Vary their size, orientation and opacity. Arrange them like the radial fibers of an owl iris, from darker indigo at the outside to brilliant turquoise-blue at the pupil, dense enough to read as one iris. The outer eyebrow and lower arc use just a few larger tapered elliptical splats, layered like owl feathers. No hard vector outlines, no flat strokes. Limit the palette to midnight blue, lapis, cobalt, cyan and a tiny ice-white reflection. Minimal, deliberate, beautiful. No busy micro-detail, no stray particles or stars, no realistic skin or fur, no human eye or white sclera, no camera lens or shutter blades, no concentric mechanical rings, no mockup. Present exactly one finished icon, complete and upright. Everything outside the tile must be genuinely transparent.

## Earlier proposals

### Version 3 · Gaussian eyes

[1024 × 1024 PNG](../packaging/icon/harfang-splat-viewer-v3-1024.png) · RGBA with a transparent background. This version returns to the charcoal, light grey and blue HARFANG owl. Each eye contains a single elliptical cyan splat.

The built-in image generation tool redrew the emblem using the original HARFANG 3D logo and the standalone owl as references. The proportions and shading vary slightly from the original artwork. The export was checked at 128, 64 and 32 pixels.

#### Version 3 prompt

Make one surgical edit to the ORIGINAL HARFANG 3D owl logo supplied. Use the owl symbol at the top of image 1 as the exact master artwork, and image 2 as confirmation of its standalone transparent icon silhouette. Extract the owl emblem alone, without any of the typography or white page. Preserve its geometry and aspect ratio exactly. This is a faithful reproduction of the existing flat mark with only the two eye interiors changed.

Only edit the eyes. In the two existing near-black rounded eye sockets under the angular brow, replace each white area with ONE luminous, elongated Gaussian splat on the dark interior of the socket. Two total. Each eye is a small cyan-blue elliptical light spot with a concentrated white icy center and a smooth radial Gaussian falloff through vibrant cyan and azure into the near-black edge of the socket. Both glow softly, each long axis parallel to its own sloping brow, slanting inward and downwards. No iris, pupils, reflections, rings, additional particles or hard edges on the light itself. Keep both eye glows entirely confined within the original eye sockets. Preserve the existing dark outlines, the pointed beak and the original stern expression.

All other parts must remain identical to the supplied logo: EXACT original silhouette and proportions of the HARFANG winged isometric cube, tall flared wing tips with two short black stripes on each side, crisp chunky charcoal outlines, light grey left wing and left face, original muted dusty steel-blue right wing and right face, solid flat light-grey diamond headdress, central black triangular beak, original short black cheek bars. Match the reference colors precisely. No gradient anywhere except the two splat eyes. No additions or restyling. Clean flat vector-quality edges.

Square 1024 × 1024 PNG, real transparent background everywhere outside the emblem, no tile, no shadow, no typography, no watermark, no frame. Center the complete owl horizontally and vertically at 87% of the canvas width with transparent padding.

### Version 2 · All Gaussian splats

[1024 × 1024 PNG](../packaging/icon/harfang-splat-viewer-v2-1024.png) · RGBA with transparent corners. The owl uses 17 elliptical splats. Three form each wing, five trace the headdress, four shape the body and two white splats form the eyes. The dark gap between them suggests the beak.

The built-in image generation tool used version 1 as the reference. The PNG was exported at 1024 × 1024 and checked at 128, 64 and 32 pixels.

#### Version 2 prompt

Edit the reference app icon to create a radically distilled, perfectly mirror-symmetric all-Gaussian version of the HARFANG owl. Keep the existing midnight navy rounded-square tile and transparent outer corners. Replace the ENTIRE owl, including its eyes and crown, with a sparse constellation of about 16 large, luminous, anisotropic Gaussian splats. The right wing of the reference suggests the material. Simplify it further and use that one visual language everywhere. No part of the old hard-edged vector logo should remain.

Think of a precise pictogram made of soft, radiant elliptical brush marks on deep midnight blue. Each individual splat is a simple elongated oval of colored light with a bright center and smoothly fading translucent edges in every direction. Distinct shapes with clean dark blue gaps. Flat light, zero outlines, no hard cuts, no shiny bubbles or 3D surfaces. A decisive silhouette at tiny Dock size.

Draw this exact composition, front-on, perfectly centered and optically balanced, filling about 78% of the tile width:
• Two identical high swept wings. Each wing is just THREE parallel elongated azure-to-cyan splats, rising outward to the left or right, largest at the top and shorter below. No flying particles.
• The owl’s iconic shallow diamond-shaped headdress, directly over the eyes, is made of FOUR slender glowing turquoise oval splats, arranged along the four sides of a low broad diamond. A small negative-space center is fine.
• TWO bold bright icy-white Gaussian ovals for eyes, softly feathered in every direction, slanting down toward the center in a determined gaze. Leave generous dark space around them. No pupils, no circles, no solid white cutouts.
• The short tapered body beneath the eyes is formed by TWO mirrored pairs of medium blue and vivid cyan elongated splats arranged in nested shallow V shapes. The beak is implied only by the central dark gap. Keep the HARFANG raised-wing proportions and compact, downward-pointing body.

The mark is intentional, sparse and serene, with a very limited cool cyan/blue/white palette. No extra motifs, no micro-dots, no stars, no random field of specks, no typography, no watermark. A single square 1024 × 1024 PNG, genuinely transparent outside the dark tile.

### Version 1 · Geometric owl with a splat wing

[1024 × 1024 PNG](../packaging/icon/harfang-splat-viewer-1024.png) · RGBA with transparent corners. The left wing retains the HARFANG silhouette. The right wing uses overlapping Gaussian ellipses.

The built-in image generation tool used the HARFANG 3D logo and the blue HARFANG Studio icon as visual references. The square result was exported at 1024 × 1024 and checked at 128, 64 and 32 pixels.

#### Version 1 prompt

Redesign the supplied HARFANG owl emblem as one finished, minimalist macOS app icon for a Gaussian splat viewer. Square 1024 × 1024 PNG, transparent outside the icon. Reference 1 gives the winged cube silhouette and angular owl eyes. Reference 2 gives the clean cyan graphic treatment. Discard all lettering.

A single dark midnight-blue rounded square with continuous smooth corners, evenly inset about 7% from the transparent canvas edges. Calm, nearly flat satin surface, a very subtle lighter top edge. Center a large, confident geometric owl occupying 76% of that tile's width. Preserve the reference's wide upward wings, diamond forehead, fierce white half-moon eyes beneath its V-shaped brow, tiny dark triangular beak and faceted pointed base. Bold simplified shapes in glacier blue, vivid cyan and azure with deep navy negative space. No strokes.

One distinctive idea: the owl's outer RIGHT wing resolves into a small, deliberately spaced fan of about nine overlapping anisotropic Gaussian splats. These are flattened elliptical patches of color with luminous centers and softly fading, translucent edges, angled upward and outward along the wing. Vary their size. A few float free at the tip, still well inside the tile. The splats themselves form the wing and preserve its silhouette. Keep the left wing and central face crisp, solid and extremely legible. Excellent optical balance and an unmistakable silhouette even at 32 pixels.

Premium, restrained graphic design, front-on, clean and uncluttered. No text, numbers, watermark, extra logos, starfield, glitter, dots scattered in the background, circuitry, glass bubbles, cartoon feathers, mockup or surrounding scene.
