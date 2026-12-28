extends RefCounted
## The Wii U game has one tower, one castle and one kind of cave, the DS game has its own: a purple tower, a castle of grey stone in blue
## halls, red earth. Where they are too far apart the picture of the Wii U game keeps its drawing and its light and gets the colours of the
## place it stands for (wish of 28 Dec: the levels could not be recognised).
##
## A paint is a list of [a colour of the Wii U picture, what it becomes]. A dot takes the nearest of them, by hue and not by brightness,
## and mixtures lie in between. Brightness stays, times that of the new colour against the old one.

const MOST := 4
const CODE := "
uniform int paints = 0;
uniform vec3 paint_from[4];
uniform vec3 paint_to[4];
uniform float paint_power = 1.0;
vec3 repaint(vec3 c) {
	if (paints == 0) return c;
	vec3 h = c / (c.r + c.g + c.b + 0.002);
	vec3 t = vec3(0.0);
	float s = 0.0;
	for (int i = 0; i < paints; i++) {
		vec3 d = h - paint_from[i];
		float w = exp(-dot(d, d) * 60.0) + 0.00001;
		t += paint_to[i] * w;
		s += w;
	}
	return pow(max(dot(c, vec3(0.2126, 0.7152, 0.0722)), 0.0), paint_power) * t / s;
}
"


static func light(c: Color) -> float: return c.r * 0.2126 + c.g * 0.7152 + c.b * 0.0722


## Gives a material (its shader has CODE in it) this paint. [] takes it away. power below 1: dark things come up, as when night becomes day
static func give(m: ShaderMaterial, paint: Array, power := 1.0) -> void:
	var from := PackedVector3Array(); var to := PackedVector3Array()
	for p: Array in paint.slice(0, MOST):
		var a := Color(p[0]).srgb_to_linear(); var b := Color(p[1]).srgb_to_linear()
		var sum := a.r + a.g + a.b + 0.002
		from.append(Vector3(a.r, a.g, a.b) / sum)
		to.append(Vector3(b.r, b.g, b.b) / maxf(pow(light(a), power), 0.0001))
	from.resize(MOST); to.resize(MOST)
	m.set_shader_parameter("paints", mini(paint.size(), MOST))
	m.set_shader_parameter("paint_from", from)
	m.set_shader_parameter("paint_to", to)
	m.set_shader_parameter("paint_power", power)
