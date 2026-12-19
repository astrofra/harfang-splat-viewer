float sigmaPixels = min(sqrt(l1), u_params.w);
float heat = sigmaPixels / (sigmaPixels + 4.0);
