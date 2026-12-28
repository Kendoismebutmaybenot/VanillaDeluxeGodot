class_name NameScreen
extends UiScreen
## The name the others see in an online game. Typed on the keyboard, or chosen here letter by letter with a controller.

const LONGEST := 12
const W := 860.0
const H := 560.0
const ROWS := ["ABCDEFGHIJ", "KLMNOPQRST", "UVWXYZ-_.!", "1234567890"]
const KEY := Vector2(68, 50)
const GAP := Vector2(10, 10)

var typed := ""
var small := true               # after the first letter the small ones come, as in a name
var then := Callable()          # when it was asked on the way to something


static func make(after := Callable()) -> NameScreen:
	var s := NameScreen.new()
	s.then = after
	return s


## The chosen name, "Player" while there is none: then everybody is called what he plays, Mario or Luigi.
static func own() -> String: return UiSettings.values.nick if str(UiSettings.values.get("nick", "")) != "" else "Player"


func build() -> void:
	wall = false
	typed = str(UiSettings.values.get("nick", ""))
	for r in ROWS.size():
		for c: String in ROWS[r]:
			add(UiItem.make("key" + c, c, Color8(52, 74, 150), _letter.bind(c)))
	add(UiItem.make("space", UiText.t("name.space"), Color8(52, 74, 150), _put.bind(" ")))
	add(UiItem.make("case", "abc", Color8(110, 90, 210), _case))
	add(UiItem.make("delete", UiText.t("online.delete"), Color8(200, 60, 50), _delete))
	add(UiItem.make("done", UiText.t("ok"), Color8(70, 180, 40), _done))
	add(UiItem.make("back", UiText.t("back" if not then.is_valid() else "later.name"), Color8(50, 50, 55), back))
	prompts = [["accept", "select"], ["back", "back"]]
	_faces()


func _box() -> Rect2: return Rect2((V.x - W) / 2.0, (V.y - H) / 2.0 - 16.0, W, H)


func place() -> void:
	var b := _box()
	var left := V.x / 2.0 - (KEY.x * 10 + GAP.x * 9) / 2.0
	for n in 40:
		items[n].rect = Rect2(Vector2(left, b.position.y + 176) + Vector2(n % 10, n / 10) * (KEY + GAP), KEY)
		items[n].scale = 0.44
	var x := left
	for e in [["space", 176.0], ["case", 110.0], ["delete", 150.0], ["back", 160.0], ["done", 140.0]]:
		item(e[0]).rect = Rect2(x, b.position.y + 176 + 4 * (KEY.y + GAP.y) + 10, e[1], 52)
		item(e[0]).scale = 0.4
		x += e[1] + (KEY.x * 10 + GAP.x * 9 - 736.0) / 4.0


func paint(d: MenuDraw) -> void:
	d.rect(Rect2(Vector2.ZERO, V), Color(0, 0.02, 0.08, 0.6 * ease_out(now / 0.16)))
	var b := _box()
	d.window(b)
	d.text(UiText.t("name.title"), Vector2(V.x / 2.0, b.position.y + 44), 0.62, MenuDraw.ORANGE, 1, 1)
	var r := Rect2(V.x / 2.0 - 240, b.position.y + 76, 480, 54)
	d.fill(r, 14, [[0.0, Color8(12, 18, 50)], [1.0, Color8(18, 26, 66)]])
	d.line(r, 14, 2.0, MenuDraw.YELLOW, MenuDraw.YELLOW)
	d.text(typed + ("_" if typed.length() < LONGEST else ""), r.get_center(), 0.52, MenuDraw.WHITE2, 1, 1, r.size.x - 30.0)
	d.text(UiText.t("name.help"), Vector2(V.x / 2.0, b.position.y + 152), 0.32, MenuDraw.WHITE2, 1, 1, W - 60.0)


func _faces() -> void:
	for n in 40: items[n].label = items[n].id.trim_prefix("key").to_lower() if small else items[n].id.trim_prefix("key")
	item("case").label = "ABC" if small else "abc"
	for i in items:
		if i.part: i.part.queue_redraw()
	if face_part: face_part.queue_redraw()


func _letter(c: String) -> void: _put(c.to_lower() if small else c)


func _put(s: String) -> void:
	var was := typed
	typed = (typed + s).left(LONGEST)
	if was == "" and typed != "": small = true
	_faces()


func _delete() -> void:
	typed = typed.left(-1)
	if typed == "": small = false
	_faces()


func _case() -> void:
	small = not small
	_faces()


func _done() -> void:
	UiSettings.values.nick = NetLink.clean(typed, LONGEST).strip_edges()
	UiSettings.save_file()
	app.open_play.renamed()
	app.pop()
	if then.is_valid(): then.call()


func back() -> void:
	UiSound.play("back")
	app.pop()
	if then.is_valid(): then.call()


func grab(e: InputEvent) -> bool:
	var key := e as InputEventKey
	if key == null or key.ctrl_pressed and not key.alt_pressed: return false
	if key.physical_keycode == KEY_BACKSPACE:
		if key.pressed: _delete()
		return true
	if key.physical_keycode in [KEY_ENTER, KEY_KP_ENTER]:
		if key.pressed and not key.echo: _done()
		return true
	if key.pressed and key.unicode >= 32 and MenuDraw.font().has_char(key.unicode):
		_put(char(key.unicode))
		return true
	return not key.pressed and key.keycode >= 32 and key.keycode < KEY_SPECIAL
