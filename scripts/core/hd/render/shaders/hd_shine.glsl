#[compute]
#version 450
// HDR: every colour stays what it is on an ordinary screen, and only what is really bright gets more light. See hd_shine.gd.
layout(local_size_x = 8, local_size_y = 8) in;
layout(set = 0, binding = 0, rgba16f) uniform restrict image2D picture;
layout(push_constant) uniform Values {
	ivec2 size;
	float gain;        // so much more light at the brightest
	float reserved;
};

void main() {
	ivec2 p = ivec2(gl_GlobalInvocationID.xy);
	if (p.x >= size.x || p.y >= size.y) return;
	vec4 c = imageLoad(picture, p);
	float light = dot(c.rgb, vec3(0.2126, 0.7152, 0.0722));
	imageStore(picture, p, vec4(clamp(c.rgb, 0.0, 1.0) * (1.0 + gain * smoothstep(1.2, 3.5, light)), c.a));
}
