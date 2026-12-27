extends Node3D
## Pipes that Mega Mario has knocked away or pushes into each other. The game draws them as flat pictures on polygons; here each one is made
## of the same parts as the pipes that stand, in its colour and with its torn end. Called by hd_scene.gd like hd_mushroom_lifts.gd:
##   step(feed, world) -> Array      after every game step: numbers of the objects that are drawn here
##   show_moment(feed, t)
## What it is stands in the object's first word (TiledPartQuadBarCreationBits): length, kind, colour. Where it is and how long it is now
## comes from the polygons.

const KIND := 0xd3
const B := HdFeed.Batch
const FULL := 25                    # kinds from here on are the same ones, for the small pipes
const LYING := 17                   # from here on they lie
const FIRST := [0, 2, 2, 0, 0, 1, 0, 2, 1, 2, 0, 2, 1, 0, 1, 0, 0, 1, 0, 0, 1, 1, 0, 0, 0]      # gPartQuadBarFirstPartKinds: 0 mouth, 1 cut straight, 2 torn
const LAST := [2, 0, 2, 0, 1, 0, 0, 1, 2, 2, 2, 0, 1, 1, 0, 0, 0, 0, 1, 0, 1, 0, 1, 0, 0]
const TONES := ["", "red", "yellow", ""]
const FLAT := 0.4                   # pressed together in depth: it flies in front of the ground and behind nobody's back
const FRONT := 17.0

var _nodes := {}                    # object -> [node, now, last, step, seen, shape]
var _of: HdWorld


func step(feed: HdFeed, world: HdWorld) -> Array:
	if world != _of:
		_of = world
		for n: Array in _nodes.values(): n[0].queue_free()
		_nodes.clear()
	for n: Array in _nodes.values(): n[4] = false
	var b: PackedInt32Array = feed.lists.get("d3_batch", PackedInt32Array())
	var corners := {}
	if world and world.things:
		for o in range(0, b.size(), B.SIZE):
			if b[o + B.OBJECT_KIND] != KIND or b[o + B.OBJECT] == 0: continue
			var id := b[o + B.OBJECT]
			var list: PackedVector2Array = corners.get(id, PackedVector2Array())
			for i in b[o + B.VERTICES]: list.append(Vector2((feed.lists.d3_place as PackedByteArray).decode_float(b[o] + i * 12), (feed.lists.d3_place as PackedByteArray).decode_float(b[o] + i * 12 + 4)))
			corners[id] = list
	var out := []
	for row in feed.object_count():
		var id := feed.object(row, HdFeed.Obj.ID)
		if corners.has(id) and _show(feed, row, id, corners[id]): out.append(id)
	for id: int in _nodes.keys():
		var n: Array = _nodes[id]
		n[0].visible = n[4]
		if not n[4] and feed.step - n[3] > 120:
			n[0].queue_free()
			_nodes.erase(id)
	return out


func _show(feed: HdFeed, row: int, id: int, p: PackedVector2Array) -> bool:
	var word := feed.object(row, HdFeed.Obj.PARAM)
	var kind := word >> 16 & 63
	var small := kind >= FULL
	if small: kind -= FULL
	if kind >= FIRST.size(): return false
	var lying := kind >= LYING
	var turn := feed.object(row, HdFeed.Obj.ROT_Z) / 65536.0 * TAU
	var along := Vector2.RIGHT.rotated(turn) if lying else Vector2.DOWN.rotated(turn)       # y goes up here: DOWN of Vector2 is up
	var side := along.orthogonal()
	var lo := Vector2(1e9, 1e9); var hi := -lo
	for q in p:
		var r := Vector2(q.dot(along), q.dot(side))
		lo = lo.min(r); hi = hi.max(r)
	var length := snappedf(hi.x - lo.x, 1.0)
	if length < 1.0: return false
	var middle := along * (lo.x + hi.x) * 0.5 + side * (lo.y + hi.y) * 0.5
	var shape := [kind, small, word >> 22 & 3, length]
	if not _nodes.has(id): _nodes[id] = [Node3D.new(), Transform3D(), Transform3D(), -99, true, []]; add_child(_nodes[id][0])
	var n: Array = _nodes[id]
	if n[5] != shape:
		n[5] = shape
		for c in n[0].get_children(): c.queue_free()
		var pipe: Node3D = _of.things.pipe_of(length, [FIRST[kind], LAST[kind]], "small" if small else TONES[word >> 22 & 3])
		pipe.transform = Transform3D(Basis(Vector3.BACK, PI / 2), Vector3(-length / 2.0, 0, 0)) * pipe.transform if lying else Transform3D(Basis(), Vector3(0, length / 2.0, 0)) * pipe.transform
		n[0].add_child(pipe)
	var move := feed.piece_offset(false)
	var at := Transform3D(Basis(Vector3.BACK, turn) * Basis.from_scale(Vector3(1, 1, FLAT)), Vector3(middle.x + move.x, middle.y + move.y, FRONT))
	if feed.step != n[3]:
		n[2] = n[1] if feed.step - n[3] < 4 and n[1].origin.distance_to(at.origin) < 40.0 else at
		n[3] = feed.step
	n[1] = at
	n[4] = true
	return true


func show_moment(feed: HdFeed, t: float) -> void:
	for id: int in _nodes:
		var n: Array = _nodes[id]
		if not n[4]: continue
		var at: Transform3D = n[2].interpolate_with(n[1], t)
		at.origin += feed.moves.get(id, Vector3.ZERO)
		n[0].transform = at
