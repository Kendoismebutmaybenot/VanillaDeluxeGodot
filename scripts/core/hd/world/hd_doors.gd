extends Node3D
## Doors while somebody goes through them. The level map has them closed (hd_props.gd, hd_halls.gd); for the moment they open the game draws
## a model of its own in front of that, with the picture of the DS on it. Here its leaves are made like the closed ones, and hang on the
## hinges of that model. Doors that the player's own Wii U files have are drawn by actors.gd. Called by hd_scene.gd:
##   step(feed, world, better) -> Dictionary   numbers of the models that are drawn here (rows of d3_model). better: names somebody else draws
##   show_moment(feed, t)

const MODEL := 12                   # numbers per row of d3_model
const HdProps := preload("hd_props.gd")
## name -> [[bone of the hinge, side it lies on], ...], width of the hole, height
const DOORS := {"W_tobira": [[[2, 1]], 32.0, 48.0], "W_tobira_o": [[[2, 1]], 32.0, 48.0], "W_tobira_b": [[[3, -1], [5, 1]], 48.0, 48.0], "W_tobira_k": [[[3, -1], [5, 1]], 48.0, 64.0]}
const FRONT := 13.0                 # before the closed one

var _nodes := {}                    # object and part -> [node, now, last, step, seen]
var _made := {}                     # what -> Node3D to copy
var _of: HdWorld


func step(feed: HdFeed, world: HdWorld, better: Callable) -> Dictionary:
	if world != _of:
		_of = world
		for n: Array in _nodes.values(): n[0].queue_free()
		for n: Node in _made.values(): n.queue_free()
		_nodes.clear()
		_made.clear()
	for n: Array in _nodes.values(): n[4] = false
	var out := {}
	var m: PackedInt32Array = feed.lists.get("d3_model", PackedInt32Array())
	if world and world.look and not m.is_empty() and String(feed.lists.get("d3_names", "")).contains("W_tobira"):
		var names := String(feed.lists.d3_names).split("\n")
		for i in m.size() / MODEL:
			var n := names[i].get_slice("\t", 0) if i < names.size() else ""
			if DOORS.has(n) and not better.call(n) and m[i * MODEL + 7] >= 3:
				_show(feed, n, i, m)
				out[i] = true
	for k in _nodes.keys():
		var n: Array = _nodes[k]
		n[0].visible = n[4]
		if not n[4] and feed.step - n[3] > 300:
			n[0].queue_free()
			_nodes.erase(k)
	return out


func _show(feed: HdFeed, name: String, row: int, m: PackedInt32Array) -> void:
	var f: PackedFloat32Array = feed.lists.d3_bone_f
	var door: Array = DOORS[name]
	var first := m[row * MODEL + 6]
	var now := feed.piece_offset(false)
	var last := feed.piece_offset(true)
	var root := _bone(f, first * 24, now)
	var kind := _kind_at(Vector2(root.origin.x + feed.mirror, root.origin.y), name)
	_put(feed, [m[row * MODEL + 2], "hole"], "hole %d %d" % [int(door[1]), int(door[2])], root, _bone(f, first * 24 + 12, last), m[row * MODEL + 5] != 0, -1.5)
	for leaf: Array in door[0]:
		var o := (first + int(leaf[0])) * 24
		_put(feed, [m[row * MODEL + 2], leaf[0]], "%s %d %d %d" % [kind, leaf[1], int(door[2]), int(f[o + 4] < 0.0)], _bone(f, o, now), _bone(f, o + 12, last), m[row * MODEL + 5] != 0, 0.0)


static func _bone(f: PackedFloat32Array, o: int, shift: Vector3) -> Transform3D:
	return Transform3D(Vector3(f[o], f[o + 1], f[o + 2]), Vector3(f[o + 3], f[o + 4], f[o + 5]), Vector3(f[o + 6], f[o + 7], f[o + 8]), Vector3(f[o + 9], f[o + 10], f[o + 11]) + shift)


## Which of the doors of the level map stands there: they look different and are the same model of the game.
func _kind_at(at: Vector2, name: String) -> String:
	if name in ["W_tobira_b", "W_tobira_k"]: return "boss"
	for y in [24.0, 8.0, 40.0]:
		for x in [-8.0, 8.0]:
			var id: int = _of.course.cells.get(Vector2i(floori((at.x + x) / 16.0), floori(-(at.y + y) / 16.0)), 0)
			if id >= 96 and id <= 101: return "iron"
			if id in [58, 60, 62]: return "up"
			if id in [59, 61, 63]: return "up"
	return "up"


func _put(feed: HdFeed, k: Array, what: String, now: Transform3D, last: Transform3D, fresh: bool, back: float) -> void:
	if not _nodes.has(k) or _nodes[k][5] != what:
		if _nodes.has(k): _nodes[k][0].queue_free()
		if not _made.has(what):
			_made[what] = _make(what)
			for g: Node in _made[what].find_children("*", "GeometryInstance3D", true, false): (g as GeometryInstance3D).layers = HdLight.SCENERY      # in the light of the closed door, else its colour changed when it opened
			_made[what].visible = false
			add_child(_made[what])
		var node: Node3D = _made[what].duplicate()
		node.visible = true
		add_child(node)
		_nodes[k] = [node, now, last, feed.step, true, what, back]
	var n: Array = _nodes[k]
	n[1] = now
	n[2] = now if fresh else last
	n[3] = feed.step
	n[4] = true


func show_moment(_feed: HdFeed, t: float) -> void:
	for n: Array in _nodes.values():
		if not n[4]: continue
		var at: Transform3D = n[2].interpolate_with(n[1], t)
		at.origin.z = FRONT + n[6]
		n[0].transform = at


# A leaf lies beside its hinge, open as in the model of the DS: closed it is turned around by half. So its front looks away here.
func _make(what: String) -> Node3D:
	var w := what.split(" ")
	var out := Node3D.new()
	if w[0] == "hole":
		var hole := HdMesh.new()
		hole.tint = Color(0.012, 0.01, 0.02)
		hole.xf.origin = Vector3(0, float(w[2]) / 2.0, 0)
		hole.add_round_box(Vector3(float(w[1]) - 1.0, float(w[2]) - 0.6, 0.8), 0.3, 1)
		_part(out, hole, "iron")
		return out
	var side := float(w[1])
	var high := float(w[2])
	var turned := Node3D.new()
	turned.transform = Transform3D(Basis(Vector3.RIGHT if w[3] == "1" else Vector3.UP, PI), Vector3.ZERO)      # the left one hangs upside down on its bone
	out.add_child(turned)
	if w[0] == "boss":
		var leaf := MeshInstance3D.new()
		leaf.mesh = _of.things.shapes.halls.boss_leaf(side)
		leaf.position = Vector3(-24.0 * side, 0, 0)
		leaf.scale = Vector3(1, high / 48.0, 1)
		turned.add_child(leaf)
		return out
	var p := HdProps.new()
	p.look = _of.look
	p.one_thing("iron_door" if w[0] == "iron" else "sign_door", {Vector2i.ZERO: 96 if w[0] == "iron" else 58}, Rect2i(0, 0, 2, 3), turned)
	for c: Node3D in turned.get_children(): c.position = Vector3(-32.0, high, 0)
	p.free()
	return out


func _part(to: Node3D, m: HdMesh, material: String) -> void:
	var node := MeshInstance3D.new()
	node.mesh = m.build()
	node.material_override = _of.look.material(material)
	to.add_child(node)
