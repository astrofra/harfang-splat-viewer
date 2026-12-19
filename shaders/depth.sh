// Solve NDC z = projection.z / projection.w for the near and far planes.
float nearZ = -u_proj2.w / (u_proj2.z - u_depth_range.x);
float farZ = -u_proj2.w / (u_proj2.z - u_depth_range.y);
float heat = 1.0 - clamp((view.z - nearZ) / (farZ - nearZ), 0.0, 1.0);
