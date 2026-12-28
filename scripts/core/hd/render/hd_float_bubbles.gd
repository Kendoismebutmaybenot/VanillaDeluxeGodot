extends Node3D
## Co-op: whoever floats back to the others, or has just joined an open game, is in a big soap bubble until he plays. Called by hd_scene.gd:
##   step(feed) -> void          after every game step
##   show_moment(feed, t)

const SHADER := preload("../wii/shaders/own_bubble.gdshader")
const FLOATS := 2                   # fourth number of coop_who
const GROW := 9.0                   # steps until it has its size. It bursts in half of that

var _nodes := {}                    # object -> [node, now, last, step, radius, size now, size last]
var _paint: ShaderMaterial
var _ball: ArrayMesh


func step(feed: HdFeed) -> void:
	var who: PackedInt32Array = feed.lists.get("coop_who", PackedInt32Array())
	for n: Array in _nodes.values(): n[6] = n[5]
	for i in range(0, who.size() - 3, 4):
		if who[i + 3] == FLOATS: _show(feed, who[i], who[i + 2])
	for id: int in _nodes.keys():
		var n: Array = _nodes[id]
		if n[3] == feed.step: continue
		n[5] -= 2.0 / GROW              # it bursts: larger and gone, see show_moment()
		_follow(feed, id)
		if n[5] <= 0.0 or feed.step - n[3] > 60:
			n[0].queue_free()
			_nodes.erase(id)


func _show(feed: HdFeed, id: int, power: int) -> void:
	if not _nodes.has(id):
		if _paint == null:
			_paint = ShaderMaterial.new()
			_paint.shader = SHADER
			_paint.render_priority = 2
			_paint.set_shader_parameter("strong", 1.0)
			var m := HdMesh.new()
			m.add_blob(Vector3.ONE, 40)
			_ball = m.build(null, _paint)
		var node := MeshInstance3D.new()
		node.mesh = _ball
		node.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
		add_child(node)
		_nodes[id] = [node, Vector3.ZERO, Vector3.ZERO, -99, 0.0, 0.0, 0.0]
	var n: Array = _nodes[id]
	n[4] = 15.0 if power == 0 or power == 5 else 20.0       # small, mini : everybody else
	_follow(feed, id)
	if n[3] < 0: n[2] = n[1]
	n[5] = minf(n[5] + 1.0 / GROW, 1.0)
	n[3] = feed.step


func _follow(feed: HdFeed, id: int) -> void:
	for row in feed.object_count():
		if feed.object(row, HdFeed.Obj.ID) != id: continue
		var n: Array = _nodes[id]
		n[2] = n[1]
		n[1] = Vector3(feed.object(row, HdFeed.Obj.X) / 4096.0, -feed.object(row, HdFeed.Obj.Y) / 4096.0 + n[4] * 0.78, HdStage.FRONT + 5.0)
		if (n[1] as Vector3).distance_to(n[2]) > 40.0: n[2] = n[1]
		return


func show_moment(feed: HdFeed, t: float) -> void:
	for id: int in _nodes:
		var n: Array = _nodes[id]
		var size := lerpf(n[6], n[5], t)
		var bursts: bool = n[3] != feed.step
		n[0].position = (n[2] as Vector3).lerp(n[1], t) + feed.moves.get(id, Vector3.ZERO)
		n[0].scale = Vector3.ONE * maxf(n[4] * (1.0 + (1.0 - size) * 0.35 if bursts else ease(size, 0.4)), 0.01)
		n[0].transparency = 1.0 - size if bursts else 0.0
	if _paint: _paint.set_shader_parameter("clock", lerpf(feed.last_time, feed.time, t) * 0.35)
