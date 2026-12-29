shader_type spatial;
render_mode blend_mix, depth_draw_never, cull_back, shadows_disabled;
// The ice of the Wii U game: its two pictures only say how bright a facet is, the colour is made here. inner: the back of the block, seen through its front.
uniform sampler2D facets : repeat_enable, filter_linear_mipmap;
uniform sampler2D gloss : repeat_disable, filter_linear_mipmap;
uniform float inner = 0.0;
void fragment() {
	float f = texture(facets, UV).r * 1.25;
	float rim = pow(1.0 - clamp(abs(dot(NORMAL, VIEW)), 0.0, 1.0), 2.0);
	float shine = texture(gloss, clamp(NORMAL.xy * 0.5 + 0.5, 0.0, 1.0)).r;
	float light = clamp(f * 0.75 + rim * 0.55 + shine * 0.45, 0.0, 1.0);
	ALBEDO = mix(vec3(0.16, 0.50, 0.86), vec3(0.90, 0.98, 1.0), light);
	EMISSION = ALBEDO * (0.18 + 0.30 * light);
	ROUGHNESS = 0.12;
	SPECULAR = 0.7;
	ALPHA = inner > 0.5 ? 0.42 + 0.35 * f : clamp(0.10 + 0.55 * f + 0.55 * rim + 0.35 * shine, 0.0, 0.9);
}
