float energy = 0.0;
for (uint bandIndex = 0u; bandIndex < 15u; ++bandIndex) {
    if (bandIndex >= storedNonDC)
        break;
    vec3 coeff = b_higher_sh[local * storedNonDC + bandIndex].xyz;
    energy += dot(coeff, coeff);
}
float magnitude = sqrt(energy);
float heat = magnitude / (1.0 + magnitude);
