shader_type spatial;
render_mode cull_disabled, diffuse_lambert, ambient_light_disabled;
#include "hd_piece.gdshaderinc"

void fragment() {
	float alpha;
	shade(ALBEDO, alpha, UV, COLOR);
	if (!FRONT_FACING) NORMAL = -NORMAL;   // the normals are the model's own, whatever way the triangle runs
	ALBEDO = turned_away(ALBEDO, NORMAL, VIEW);
	if (star_low.a > 0.5) ALBEDO = star_paint(ALBEDO, NORMAL);
	ROUGHNESS = rough;
	SPECULAR = shine;
	EMISSION = ALBEDO * (1.0 - lit) + (soft > 0.5 ? ALBEDO * CHARACTER_BASE : character_light(NORMAL, VIEW, ALBEDO)) * lit;
	ALBEDO *= lit;
}
