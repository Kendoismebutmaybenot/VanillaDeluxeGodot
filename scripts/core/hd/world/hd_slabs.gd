extends Node3D
## The stone slabs that slide in towers and castles, some with spikes on their sides. The game draws each one as up to nine flat pictures (NinePartQuad)
## and up to two rows of spikes, and leaves out what is not in the picture. Here a slab is one solid body with a rim. Called by hd_scene.gd
## like hd_loose_pipes.gd:
##   step(feed, world) -> Array      after every game step: numbers of the objects that are drawn here
##   show_moment(feed, t)

const B := HdFeed.Batch
const EDGES := 0xa8                 # DamagingEdgeMover: its first word has the size with the spikes and which sides have them
const LIFTS := {0xa5: 7, 0xa6: 15, 0xa7: 15}     # VerticalMover, HorizontalMover: which bits are the width
const SIDES := [[], ["up"], ["down"], ["up", "down"], ["right"], ["left"], ["right", "left"], []]
const T := 16.0
const STONE := Color("#a0bca8")     # olive on the DS; the lamps of the towers are warm
const DARK := Color("#74897a")
const LIGHT := Color("#e8f4ea")
const DEEP := 15.0
const FRONT := 7.5                  # they slide past in front of the walls

var _nodes := {}                    # object -> [node, now, last, step, seen, shape]
var _made := {}                     # shape -> Mesh
var _of: HdWorld


func step(feed: HdFeed, world: HdWorld) -> Array:
	if world != _of:
		_of = world
		for n: Array in _nodes.values(): n[0].queue_free()
		_nodes.clear()
		_made.clear()
	for n: Array in _nodes.values(): n[4] = false
	var out := []
	if world and world.look:
		var b: PackedInt32Array = feed.lists.get("d3_batch", PackedInt32Array())
		var parts := {}
		for o in range(0, b.size(), B.SIZE):
			var kind := b[o + B.OBJECT_KIND]
			if kind != EDGES and not LIFTS.has(kind) or b[o + B.OBJECT] == 0 or b[o + B.VERTICES] < 4: continue
			var place: PackedByteArray = feed.lists.d3_place
			var list: Array = parts.get_or_add(b[o + B.OBJECT], [])
			for q in b[o + B.VERTICES] / 4:
				var at := b[o] + q * 48
				var r := Rect2(place.decode_float(at), place.decode_float(at + 4), 0, 0)
				for i in range(1, 4): r = r.expand(Vector2(place.decode_float(at + i * 12), place.decode_float(at + i * 12 + 4)))
				list.append(r)
		if not parts.is_empty():
			for row in feed.object_count():
				var id := feed.object(row, HdFeed.Obj.ID)
				if parts.has(id) and _show(feed, id, feed.object(row, HdFeed.Obj.KIND), feed.object(row, HdFeed.Obj.PARAM), parts[id]): out.append(id)
	for id: int in _nodes.keys():
		var n: Array = _nodes[id]
		n[0].visible = n[4]
		if not n[4] and feed.step - n[3] > 300:
			n[0].queue_free()
			_nodes.erase(id)
	return out


## [width and height of the stone, sides with spikes]
static func shape_of(kind: int, word: int) -> Array:
	if LIFTS.has(kind): return [Vector2(maxi(2, (word & int(LIFTS[kind])) + 1), 1 << (word >> 12 & 3)) * T, []]
	var sides: Array = SIDES[word >> 24 & 7]
	var beside := int(sides.has("left")) + int(sides.has("right"))
	var above := int(sides.has("up")) + int(sides.has("down"))
	return [Vector2(maxi((word & 15) + 1, 2 + beside) - beside, maxi((word >> 4 & 15) + 1, 1 + above) - above) * T, sides]


## Where the whole slab lies when only some of its nine pictures are there: the others lie outside, on the side of the picture it is at.
## middle: of the picture. Empty = nothing of the stone is there.
static func whole(size: Vector2, parts: Array, middle: Vector2) -> Rect2:
	var there := Rect2()
	for r: Rect2 in parts:
		var wide := absf(r.size.x - T) < 0.5 or absf(r.size.x - size.x + 2.0 * T) < 0.5
		var high := absf(r.size.y - T / 2) < 0.5 or absf(r.size.y - size.y + T) < 0.5
		if wide and high: there = r if there == Rect2() else there.merge(r)      # else spikes
	if there == Rect2(): return there
	var at := there.position
	var missing := size - there.size
	if absf(missing.x - 2.0 * T) < 0.5 and there.size.x > T + 0.5: at.x -= T                # only the middle: it is wider than the picture
	elif missing.x > 0.5 and there.get_center().x < middle.x: at.x -= missing.x
	if absf(missing.y - T) < 0.5 and there.size.y > T / 2 + 0.5 and parts.all(func(r: Rect2) -> bool: return r.size.y > T / 2 + 0.5): at.y -= T / 2
	elif missing.y > 0.5 and there.get_center().y < middle.y: at.y -= missing.y
	return Rect2(at, size)


func _show(feed: HdFeed, id: int, kind: int, word: int, parts: Array) -> bool:
	var shape := shape_of(kind, word)
	var r := whole(shape[0], parts, Vector2(feed.camera.x + 128.0, -feed.camera.y - 96.0))
	if r == Rect2(): return false
	if not _nodes.has(id): _nodes[id] = [MeshInstance3D.new(), Vector3.ZERO, Vector3.ZERO, -99, true, []]; add_child(_nodes[id][0])
	var n: Array = _nodes[id]
	if n[5] != shape:
		n[5] = shape
		if not _made.has(shape): _made[shape] = _mesh(shape[0], shape[1])
		n[0].mesh = _made[shape]
		n[0].layers = HdLight.SCENERY
	var move := feed.piece_offset(false)
	var middle := r.get_center()
	var at := Vector3(middle.x + move.x, middle.y + move.y, FRONT)
	if feed.step != n[3]:
		n[2] = n[1] if feed.step - n[3] < 4 and n[1].distance_to(at) < 24.0 else at
		n[3] = feed.step
	n[1] = at
	n[4] = true
	return true


func show_moment(feed: HdFeed, t: float) -> void:
	for id: int in _nodes:
		var n: Array = _nodes[id]
		if n[4]: n[0].position = (n[2] as Vector3).lerp(n[1], t) + feed.moves.get(id, Vector3.ZERO)


## The stone around 0: a body, a rim of small light stones along its edge, and steel points on some sides.
func _mesh(size: Vector2, sides: Array) -> ArrayMesh:
	var m := HdMesh.new()
	m.tint = DARK
	m.add_round_box(Vector3(size.x - 0.4, size.y - 0.4, DEEP), 1.4, 3)
	m.tint = STONE
	m.xf.origin = Vector3(0, 0, DEEP / 2)
	m.add_plate(_corners(size - Vector2(5.0, 5.0), 1.2), 1.0, 0.5, 2)
	m.add_plate(_corners(size - Vector2(8.0, 8.0), 1.2), 2.4, 0.8, 3)
	m.tint = LIGHT
	var h := size / 2 - Vector2(1.25, 1.25)
	for side in 2:                    # along x, along y
		var long := (h.x if side == 0 else h.y) * 2.0
		var count := maxi(2, roundi(long / 4.0))
		for i in count + (1 if side == 0 else 0):
			if side == 1 and i == 0: continue       # the corners belong to the others
			var along := -long / 2 + long * i / count
			for end: float in [-1.0, 1.0]:
				m.xf.origin = Vector3(along, end * h.y, 7.2) if side == 0 else Vector3(end * h.x, along, 7.2)
				m.add_round_box(Vector3(3.3, 2.1, 2.6) if side == 0 else Vector3(2.1, 3.3, 2.6), 0.8, 2)
	var out := m.build(null, _of.look.material("block"))
	if sides.is_empty(): return out
	var s := HdMesh.new()
	for name: String in sides:
		var turn: float = {"up": 0.0, "down": PI, "left": PI / 2, "right": -PI / 2}[name]
		var upright := name in ["up", "down"]
		var long := size.x if upright else size.y
		for i in int(long / 8.0):
			for z: float in [4.0, -4.5]:
				var p := Vector3(-long / 2 + 4.0 + i * 8.0, (size.y if upright else size.x) / 2, z)
				s.xf = Transform3D(Basis(Vector3.BACK, turn), Vector3.ZERO) * Transform3D(Basis(), p)
				s.tint = Color("#eef6ff") if z > 0.0 else Color("#b4c0d0")
				s.add_lathe(PackedVector2Array([Vector2(0, 15.4), Vector2(0.5, 14.8), Vector2(3.6, 2.2), Vector2(3.8, 1.2)]), 12)
				s.tint = Color("#5c6a78")
				s.add_lathe(PackedVector2Array([Vector2(3.8, 1.2), Vector2(4.2, 0.9), Vector2(4.2, 0)]), 12)
	return s.build(out, _of.look.material("pole"))


static func _corners(size: Vector2, r: float) -> PackedVector2Array:
	var out := PackedVector2Array()
	var h := size / 2 - Vector2(r, r)
	for q in 4:
		for i in 4:
			var a := PI / 2 * q + PI / 6 * i
			out.append(Vector2([h.x, -h.x, -h.x, h.x][q], [h.y, h.y, -h.y, -h.y][q]) + Vector2(cos(a), sin(a)) * r)
	return out
