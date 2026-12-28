class_name HdCave
extends Node3D
## The cave below an open landscape. Two levels of the desert have one tall background on the DS, dunes above and rock below (HdCourse.CAVES),
## and it goes up and down with the level one to one. So does this wall: it stands close behind the ground, in front of all the scenery of the
## style, and hides it from that line on. Sideways it moves half as fast as the level, like the picture of the DS.

const HdRock := preload("hd_rock.gd")
const STAGE := -100.0      # behind the ground, before the nearest hills of every style
const ALONG := 0.5

var _node := Node3D.new()


## from: its upper line, to: the lowest line of the level that is seen, both y down. width: of the level
func build(from: float, to: float, width: float, style: String) -> void:
	add_child(_node)
	var look := HdTheme.open(["base", "cave", "cave_desert"], style)
	var halls := MeshInstance3D.new()
	var wide := width * ALONG + 1200.0
	halls.mesh = HdHalls.wall(wide, to - from + 400.0)
	halls.material_override = look.material("cavern")
	_put(halls, Vector3(-600.0, -from, -40.0))
	var rock := HdRock.cave_wall(look)
	var hollow := [HdRock.chamber(look, 1, "chamber", false), HdRock.chamber(look, 2, "chamber", false)]
	var row := 0
	while from + row * 256.0 < to + 60.0:
		var y := -from - row * 256.0 - 128.0
		var x := -768.0
		while x < width * ALONG + 700.0:
			_mesh(rock, Vector3(x, y, 0.0))
			x += 512.0
		x = -640.0 - 118.0 * (row % 2)
		while x < width * ALONG + 500.0:
			_mesh(hollow[row % 2], Vector3(x, y - 6.0, -8.0))
			x += 256.0
		row += 1


func _mesh(mesh: Mesh, at: Vector3) -> void:
	var m := MeshInstance3D.new()
	m.mesh = mesh
	_put(m, at)


func _put(m: MeshInstance3D, at: Vector3) -> void:
	m.position = at
	m.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
	_node.add_child(m)


func look_at_view(camera: Vector3) -> void:
	var size := (camera.z - STAGE) / camera.z
	_node.scale = Vector3.ONE * size
	_node.position = Vector3(camera.x - size * ALONG * camera.x, camera.y - size * camera.y, STAGE)
