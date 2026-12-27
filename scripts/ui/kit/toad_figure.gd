class_name ToadFigure
## Yellow Toad and Blue Toad for the menus, where the brothers are figures of the DS game: the shape of toad_shape.gd on the bones of the
## small brothers. The game itself draws the same one (core/coop/coop_toad.cpp).
##
##   ToadFigure.dress(skeleton, 1)      takes the place of the body on a skeleton of NitroModel.build
##   ToadFigure.head(1)                 his head, for the bone face_1

const SIZE := 0.693                # his body against that of a brother, as in the Wii U game. The head stays as large
const SHADOW := 0.62               # how dark the darkest shadow is
const HEAD_SCALE := 4.0            # heads are four times as small in the list


static func dress(skel: Skeleton3D, look: int) -> void:
	for m: Node in skel.find_children("*", "MeshInstance3D", true, false): m.free()
	var skin := Skin.new()
	for i in skel.get_bone_count(): skin.add_bind(i, Transform3D.IDENTITY)      # every corner is given from its bone
	var body := MeshInstance3D.new()
	body.mesh = _mesh(ToadShape.SMALL_BODY, look, 1.0, true)
	body.skin = skin
	skel.add_child(body)
	body.skeleton = NodePath("..")
	skel.scale = Vector3.ONE * SIZE


static func head(look: int) -> MeshInstance3D:
	var out := MeshInstance3D.new()
	out.mesh = _mesh(ToadShape.SMALL_HEAD, look, HEAD_SCALE / SIZE, false)
	return out


static func _mesh(strips: Array, look: int, scale: float, bones: bool) -> ArrayMesh:
	var place := PackedVector3Array(); var normal := PackedVector3Array(); var colour := PackedColorArray()
	var bone := PackedInt32Array(); var weight := PackedFloat32Array(); var corner := PackedInt32Array()
	var at := 0
	while at < strips.size():
		var c := Color.hex((ToadShape.COLOURS[look - 1][strips[at]] << 8) | 0xff)
		var n: int = strips[at + 1]
		at += 2
		var first := place.size()
		for i in n:
			place.append(Vector3(strips[at + 1], strips[at + 2], strips[at + 3]) * scale)
			normal.append(Vector3(strips[at + 4], strips[at + 5], strips[at + 6]).normalized())
			var s: float = 1.0 - SHADOW * float(strips[at + 7]) / 255.0       # a little warmer in the shadow, as in hd_piece.gdshaderinc
			colour.append(Color(c.r * s, c.g * pow(s, 1.12), c.b * pow(s, 1.14)))
			if bones:
				bone.append_array([int(strips[at]), 0, 0, 0])
				weight.append_array([1.0, 0.0, 0.0, 0.0])
			at += 8
			if i > 1: corner.append_array([first + i - 2, first + i, first + i - 1] if i % 2 == 0 else [first + i - 1, first + i, first + i - 2])
	var all := []
	all.resize(Mesh.ARRAY_MAX)
	all[Mesh.ARRAY_VERTEX] = place
	all[Mesh.ARRAY_NORMAL] = normal
	all[Mesh.ARRAY_COLOR] = colour
	all[Mesh.ARRAY_INDEX] = corner
	if bones:
		all[Mesh.ARRAY_BONES] = bone
		all[Mesh.ARRAY_WEIGHTS] = weight
	var out := ArrayMesh.new()
	out.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, all)
	var mat := StandardMaterial3D.new()
	mat.vertex_color_use_as_albedo = true
	mat.vertex_color_is_srgb = true
	mat.shading_mode = BaseMaterial3D.SHADING_MODE_PER_VERTEX
	out.surface_set_material(0, mat)
	return out
