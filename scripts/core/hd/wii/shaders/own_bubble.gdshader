shader_type spatial;
// A bubble of air: clear in the middle, bright at the edge, with one round light.
render_mode unshaded, cull_back, depth_draw_never;
uniform float clock = 0.0;
uniform float strong = 0.0;         // 1: around a player, its rim can be seen from afar

void vertex() {
	VERTEX += NORMAL * sin(clock * 5.0 + VERTEX.y * 2.6) * 0.022;
}

void fragment() {
	float edge = 1.0 - clamp(dot(NORMAL, VIEW), 0.0, 1.0);
	float ring = pow(edge, mix(2.6, 1.5, strong));
	float spot = mix(smoothstep(0.945, 0.965, dot(NORMAL, normalize(vec3(-0.46, 0.50, 0.73)))), smoothstep(0.978, 0.988, dot(NORMAL, normalize(vec3(-0.56, 0.62, 0.55)))), strong);
	float low = smoothstep(0.90, 0.99, dot(NORMAL, normalize(vec3(0.55, -0.60, 0.58)))) * 0.35;
	ALBEDO = mix(vec3(0.22, 0.60, 0.98), vec3(0.78, 0.96, 1.0), ring);
	ALBEDO = mix(ALBEDO, vec3(1.0), max(spot, low));
	ALPHA = clamp(max(0.13 + 0.80 * ring, max(spot * 0.95, low)), 0.0, 1.0);
}
