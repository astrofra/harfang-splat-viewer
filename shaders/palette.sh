// Violet to teal to yellow. Retain the renderer's Gaussian falloff and blending.
color = mix(vec3(0.25, 0.06, 0.48), vec3(0.02, 0.68, 0.63), min(2.0 * heat, 1.0));
color = mix(color, vec3(1.0, 0.90, 0.18), max(2.0 * heat - 1.0, 0.0));
