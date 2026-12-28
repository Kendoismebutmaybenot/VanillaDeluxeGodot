extends Node3D
## The clouds one walks on in the bonus rooms and in World 7 (CloudPlatform). The game draws each one as a strip of pictures whose upper edge
## is a curve: it sinks in where somebody stands. Here it is a round body along that curve, and the puffs on it sink in with it.
## Called by hd_scene.gd like hd_loose_pipes.gd:
##   step(feed, world) -> Array      after every game step: numbers of the objects that are drawn here
##   show_moment(feed, t)

const KIND := 0xc9
const B := HdFeed.Batch
const LAYER := 3.0                  # where its middle lies
const WHITE := Color("#ffffff")
const LOW := Color("#a9d2f2")
const EDGE := Color("#8fc4e8")      # a fine line where one can stand, as on the DS: white on white could not be seen
## The body from its back over the top to its lower front: [below the edge, depth, which way it looks]
const ROUND := [[0.6, -7.0, Vector2(1.0, -0.2)], [0.0, -2.0, Vector2(1, 0)], [0.0, 2.5, Vector2(1, 0.05)], [0.5, 5.0, Vector2(0.9, 0.45)], [0.7, 5.2, Vector2(0.9, 0.45)], [1.2, 5.9, Vector2(0.85, 0.5)], [2.6, 7.4, Vector2(0.55, 0.85)],
	[6.0, 8.4, Vector2(0.1, 1)], [11.0, 8.0, Vector2(-0.25, 1)], [17.0, 5.5, Vector2(-0.7, 0.7)], [20.0, 1.0, Vector2(-1, 0.1)]]

var _clouds := {}                   # object -> {node, body, puffs: [node, x, below, ...], line, step, seen}
var _ball: ArrayMesh
var _paint: Material
var _of: HdWorld


func step(feed: HdFeed, world: HdWorld) -> Array:
	if world != _of:
		_of = world
		_ball = null
		_paint = null
		for c: Dictionary in _clouds.values(): c.node.queue_free()
		_clouds.clear()
	var lines := {}
	if world and world.look:
		var b: PackedInt32Array = feed.lists.get("d3_batch", PackedInt32Array())
		for o in range(0, b.size(), B.SIZE):
			if b[o + B.OBJECT_KIND] != KIND or b[o + B.OBJECT] == 0: continue
			var place: PackedByteArray = feed.lists.d3_place
			var line: Dictionary = lines.get_or_add(b[o + B.OBJECT], {})
			for i in b[o + B.VERTICES]:
				var x := snappedf(place.decode_float(b[o] + i * 12), 0.25)
				var y := place.decode_float(b[o] + i * 12 + 4)
				line[x] = maxf(line.get(x, -INF), y)
	var out := []
	var move := feed.piece_offset(false)
	for id: int in lines:
		var line := PackedVector2Array()
		var at: Array = lines[id].keys()
		at.sort()
		for x: float in at: line.append(Vector2(x + move.x, lines[id][x] + move.y))
		if line.size() < 2 or line[-1].x - line[0].x < 8.0: continue
		_show(feed, id, line)
		out.append(id)
	for id: int in _clouds.keys():
		var c: Dictionary = _clouds[id]
		c.node.visible = c.step == feed.step
		if feed.step - c.step > 300:
			c.node.queue_free()
			_clouds.erase(id)
	return out


func _show(feed: HdFeed, id: int, line: PackedVector2Array) -> void:
	var c: Dictionary = _clouds.get(id, {})
	if c.is_empty():
		c = {"node": Node3D.new(), "body": MeshInstance3D.new(), "puffs": [], "line": PackedVector2Array(), "ends": Vector2.ZERO}
		c.body.layers = HdLight.SCENERY
		c.body.material_override = _soft()
		c.node.add_child(c.body)
		add_child(c.node)
		_clouds[id] = c
	c.step = feed.step
	if c.line == line: return
	c.line = line
	c.body.mesh = _body(line)
	var ends := Vector2(line[0].x, line[-1].x)
	if c.ends != ends:                  # it comes into the picture, or there is more of it now
		c.ends = ends
		for p: Array in c.puffs: p[0].queue_free()
		c.puffs = _puffs(ends)
		for p: Array in c.puffs: c.node.add_child(p[0])
	for p: Array in c.puffs: p[0].position.y = height(line, p[1]) - p[2]


func show_moment(feed: HdFeed, _t: float) -> void:
	for id: int in _clouds: _clouds[id].node.position = feed.moves.get(id, Vector3.ZERO)


static func height(line: PackedVector2Array, x: float) -> float:
	for i in line.size() - 1:
		if x <= line[i + 1].x: return lerpf(line[i].y, line[i + 1].y, clampf((x - line[i].x) / maxf(line[i + 1].x - line[i].x, 0.001), 0.0, 1.0))
	return line[-1].y


func _soft() -> Material:
	if _paint == null:
		_paint = _of.look.material("matte").duplicate()
		_paint.set_shader_parameter("grain", 0.03)
	return _paint


func _body(line: PackedVector2Array) -> ArrayMesh:
	var m := HdMesh.new()
	var from := line[0].x + 3.0
	var to := line[-1].x - 3.0
	var count := maxi(2, ceili((to - from) / 4.0))
	for i in count + 1:
		var x := lerpf(from, to, float(i) / count)
		var end := 1.0 - clampf((minf(x - from, to - x) + 1.0) / 14.0, 0.0, 1.0)
		var full := sqrt(1.0 - end * end)          # its ends are round, too
		var y := height(line, x)
		var slope := (height(line, x + 1.0) - height(line, x - 1.0)) / 2.0
		for r: Array in ROUND:
			var out: Vector2 = r[2]
			m.vert(Vector3(x, y - r[0] * (1.0 if r[0] < 3.0 else lerpf(0.6, 1.0, full)), LAYER + r[1] * full), Vector3(-slope * maxf(out.x, 0.0), out.x, out.y).normalized(), Vector2.ZERO, EDGE if r[0] < 0.8 else WHITE.lerp(LOW, clampf((r[0] - 2.0) / 16.0, 0.0, 1.0)))
	m.grid(0, count + 1, ROUND.size(), true)
	return m.build()


# Where they are follows from the place in the level alone, so nothing jumps when more of the cloud comes into the picture.
func _puffs(ends: Vector2) -> Array:
	if _ball == null:
		var m := HdMesh.new()
		m.add_blob(Vector3.ONE, 26)
		for i in m.v.size(): m.col[i] = WHITE.lerp(LOW, clampf(0.45 - m.v[i].y * 0.75, 0.0, 1.0))
		_ball = m.build(null, _soft())
	var out := []
	var put := func(x: float, below: float, r: Vector3, z: float) -> void:
		var n := MeshInstance3D.new()
		n.mesh = _ball
		n.layers = HdLight.SCENERY
		n.position = Vector3(x, 0, LAYER + z)
		n.scale = r
		out.append([n, x, below])
	for e in 2:                         # its round ends
		var x := ends.x + 7.6 if e == 0 else ends.y - 7.6
		put.call(x, 8.0, Vector3(8.0, 8.0, 8.0), 0.0)
		put.call(x + (5.0 if e == 0 else -5.0), 15.0, Vector3(9.0, 8.0, 7.0), 1.0)
	for k in range(floori(ends.x / 13.0), ceili(ends.y / 13.0) + 1):
		var luck := fposmod(sin(k * 12.9898) * 43758.5453, 1.0)
		var x := (k + 0.5 + (luck - 0.5) * 0.35) * 13.0
		var side := minf(x - ends.x, ends.y - x)
		if side < 12.0: continue
		var r := lerpf(8.5, 11.5, luck) * clampf(0.6 + side / 50.0, 0.6, 1.0)
		put.call(x, 17.0 + luck * 2.0, Vector3(r, r * 0.92, 7.5), 1.5 + 2.0 * fposmod(luck * 7.0, 1.0))
		if k % 2 == 0: put.call(x + 6.0, 9.5 + luck, Vector3(8.5, 5.6, 4.0), 5.0)
	return out
