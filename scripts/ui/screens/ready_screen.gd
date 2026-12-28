class_name ReadyScreen
extends UiScreen
## The first start with a 3D style: the graphics card makes the shaders, once for this version, this card and this style. It has begun behind
## the menu. Who is faster than that sees how far it is, instead of a game that stops again and again. Nobody has to wait for it.

const W := 760.0
const H := 300.0

var then := Callable()      # what was chosen
var _part := 0.0            # shown, it follows the real one smoothly
var _over := false


static func needed() -> bool:
	return UiSettings.num("graphics") == 1 and HdScene.early_part() < 1.0 and not HdScene.known()


static func make(what: Callable) -> ReadyScreen:
	var s := ReadyScreen.new()
	s.then = what
	return s


func build() -> void:
	wall = false
	add(UiItem.make("now", UiText.t("ready.now"), Color8(40, 120, 220), _go))
	prompts = [["accept", "ready.now"], ["back", "back"]]


func _go() -> void:
	if _over: return
	_over = true
	app.pop()
	then.call()


func _process(delta: float) -> void:
	super(delta)
	var real := HdScene.early_part()
	_part = move_toward(_part, real, delta * (2.0 if real >= 1.0 else 0.4))
	if face_part: face_part.queue_redraw()
	if _part >= 1.0: _go()


func _box() -> Rect2: return Rect2((V.x - W) / 2.0, (V.y - H) / 2.0, W, H)


func place() -> void:
	items[0].rect = Rect2(V.x / 2.0 - 130.0, _box().end.y - 84.0, 260, 56)


func paint(d: MenuDraw) -> void:
	d.rect(Rect2(Vector2.ZERO, V), Color(0, 0.02, 0.08, 0.55 * ease_out(now / 0.16)))
	var b := _box()
	d.window(b)
	d.text(UiText.t("ready.title"), Vector2(V.x / 2.0, b.position.y + 50.0), 0.6, MenuDraw.ORANGE, 1, 1, W - 60.0)
	d.text_box(UiText.t("ready.info"), Vector2(V.x / 2.0, b.position.y + 82.0), 0.36, W - 90.0, 32, MenuDraw.WHITE2, 1)
	var r := Rect2(b.position.x + 60.0, b.position.y + 156.0, W - 120.0, 34.0)
	d.bar(r, Color8(16, 24, 60), 1.0, 12)
	if _part > 0.02: d.bar(Rect2(r.position + Vector2(4, 4), Vector2(maxf((r.size.x - 8.0) * _part, 26.0), 26.0)), Color8(70, 190, 50), 1.0, 9)
	d.text("%d %%" % roundi(_part * 100.0), r.get_center(), 0.36, MenuDraw.WHITE2, 1, 1)


func back() -> void:
	UiSound.play("back")
	app.pop()
