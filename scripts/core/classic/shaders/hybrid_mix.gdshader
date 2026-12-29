shader_type canvas_item;
render_mode unshaded, blend_disabled;
uniform sampler2D models : filter_linear, repeat_disable;
uniform sampler2D under : filter_nearest, repeat_disable;
void fragment() {
	vec4 bg = texture(TEXTURE, UV);
	vec4 u = texture(under, UV);
	vec4 m = texture(models, UV);
	COLOR = vec4(clamp(bg.rgb + (m.rgb - u.rgb) * (m.a * u.a), vec3(0.0), vec3(1.0)),1.0);
}
