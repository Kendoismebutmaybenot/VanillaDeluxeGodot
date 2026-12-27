class_name CheevoScreen
extends UiScreen
## RetroAchievements: sign in, on or off, the list of the achievements of the game, sign out. Everything it does is in Cheevos.

const W := 1000.0
const H := 560.0
const SC := 0.36
const ROW := 74.0
const ROWS := 4
const LONGEST := 64

var cheevos: Cheevos
var typed := {"name": "", "word": ""}      # the password is only here while the screen is open
var top := 0


## A line to type in.
class Field extends UiItem:
	var owner_screen: CheevoScreen

	func draw(d: MenuDraw, focused: bool) -> void:
		var r := Rect2(Vector2.ZERO, rect.size)
		d.fill(r, 14, [[0.0, Color8(12, 18, 50)], [1.0, Color8(18, 26, 66)]])
		d.line(r, 14, 2.5 if focused else 1.5, MenuDraw.YELLOW if focused else Color(1, 1, 1, 0.5), MenuDraw.YELLOW if focused else Color(1, 1, 1, 0.3))
		var s: String = owner_screen.typed[id]
		if id == "word":
			s = "*".repeat(s.length())
		d.text((s if s != "" else label) + ("_" if focused else ""), Vector2(18, r.size.y / 2.0), 0.42, MenuDraw.WHITE2 if s != "" else MenuDraw.GREY, 0, 1, r.size.x - 36.0)


static func make(from: Cheevos) -> CheevoScreen:
	var s := CheevoScreen.new()
	s.cheevos = from
	return s


func build() -> void:
	wall = false
	cheevos.changed.connect(_renew)
	cheevos.ask_list()
	cheevos.ask_site()
	_fill()


func _exit_tree() -> void:
	typed.word = ""
	if cheevos.changed.is_connected(_renew):
		cheevos.changed.disconnect(_renew)


func _fill() -> void:
	for i in items:
		if i.part: i.part.queue_free()
	items.clear()
	if cheevos.signed_in():
		add(UiItem.make("on", UiText.t("cheevo.is_on" if cheevos.on else "cheevo.is_off"), Color8(70, 180, 40) if cheevos.on else Color8(90, 90, 100), func(): cheevos.set_on(not cheevos.on)))
		add(UiItem.make("out", UiText.t("cheevo.out"), Color8(210, 50, 45), func(): app.push(AskScreen.ask(UiText.t("cheevo.out.sure"), cheevos.sign_out))))
		add(UiItem.make("back", UiText.t("back"), Color8(50, 50, 55), back))
		prompts = [["sides", "select"], ["updown", "cheevo.scroll"], ["back", "back"]]
	elif cheevos.site == Cheevos.Site.REFUSES:      # nobody has to type a password for nothing
		add(UiItem.make("back", UiText.t("back"), Color8(50, 50, 55), back))
		prompts = [["back", "back"]]
	else:
		for id: String in ["name", "word"]:
			var f := Field.new()
			f.id = id
			f.label = UiText.t("cheevo." + id)
			f.owner_screen = self
			f.press = _next
			add(f)
		add(UiItem.make("in", UiText.t("cheevo.in"), Color8(70, 180, 40), _sign_in))
		add(UiItem.make("back", UiText.t("back"), Color8(50, 50, 55), back))
		prompts = [["updown", "select"], ["accept", "ok"], ["back", "back"]]
	focus = clampi(focus, 0, items.size() - 1)


func _renew() -> void:
	if cheevos.signed_in():
		typed.word = ""
	_fill()
	top = clampi(top, 0, maxi(0, cheevos.list.size() - ROWS))
	place()
	face_part.queue_redraw()


func _box() -> Rect2:
	return Rect2((V.x - W) / 2.0, (V.y - H) / 2.0 - 16.0, W, H)


func place() -> void:
	var b := _box()
	for i in items:
		match i.id:
			"name": i.rect = Rect2(b.position.x + 200, b.position.y + 214, 600, 56)
			"word": i.rect = Rect2(b.position.x + 200, b.position.y + 290, 600, 56)
			"in": i.rect = Rect2(V.x / 2.0 - 330, b.end.y - 84, 310, 58)
			"on": i.rect = Rect2(b.position.x + 40, b.end.y - 84, 330, 58)
			"out": i.rect = Rect2(b.position.x + 400, b.end.y - 84, 270, 58)
			"back": i.rect = Rect2(b.position.x + 700, b.end.y - 84, 260, 58) if cheevos.signed_in() else Rect2(V.x / 2.0 + (20 if cheevos.site != Cheevos.Site.REFUSES else -155), b.end.y - 84, 310, 58)


func paint(d: MenuDraw) -> void:
	d.rect(Rect2(Vector2.ZERO, V), Color(0, 0.02, 0.08, 0.6 * ease_out(now / 0.16)))
	var b := _box()
	d.card(b.grow(8), 36)
	d.fill(b, 28, [[0.0, Color8(40, 66, 138)], [1.0, Color8(22, 34, 82)]])
	d.line(b, 28, 1.5, Color8(12, 18, 50), Color8(12, 18, 50))
	d.text("RetroAchievements", Vector2(V.x / 2.0, b.position.y + 46), 0.68, MenuDraw.ORANGE, 1, 1)
	if cheevos.signed_in():
		_paint_list(d, b)
		return
	d.text_box(UiText.t("cheevo.about"), Vector2(V.x / 2.0, b.position.y + 82), SC, W - 90.0, 32, MenuDraw.WHITE2, 1)
	var line := UiText.t("cheevo.busy") if cheevos.busy else UiText.t(cheevos.trouble) if cheevos.trouble != "" else UiText.t("cheevo.safe")
	d.text_box(line, Vector2(V.x / 2.0, b.position.y + (366 if cheevos.site != Cheevos.Site.REFUSES else 236)), SC, W - 90.0, 32, MenuDraw.GOLD if cheevos.trouble != "" and not cheevos.busy else MenuDraw.WHITE2, 1)


func _paint_list(d: MenuDraw, b: Rect2) -> void:
	var g := cheevos.game
	var line := UiText.t("cheevo.as") % [cheevos.shown, cheevos.points]
	if int(g.get("count", 0)) > 0:
		line += ", " + UiText.t("cheevo.count") % [cheevos.list.filter(func(a: Array) -> bool: return int(a[4]) == 1).size(), int(g.count)]
	d.text(line, Vector2(V.x / 2.0, b.position.y + 92), SC, MenuDraw.WHITE2, 1, 1, W - 80.0)
	var x := b.position.x + 40
	var y := b.position.y + 118
	if cheevos.list.is_empty():
		d.text_box(UiText.t(cheevos.trouble if cheevos.trouble != "" else "cheevo.empty"), Vector2(V.x / 2.0, y + 90), SC, W - 160.0, 34, MenuDraw.WHITE2, 1)
	for n in range(top, mini(top + ROWS, cheevos.list.size())):
		var a: Array = cheevos.list[n]
		var state := int(a[4])
		var r := Rect2(x, y + (n - top) * (ROW + 4.0), W - 80.0, ROW)
		d.plate(r, Color8(26, 44, 96) if state != 2 else Color8(58, 64, 84), 0.9, 16)
		var tint: Array = MenuDraw.GOLD if state == 1 else MenuDraw.WHITE2 if state == 0 else MenuDraw.GREY
		d.text(a[1], r.position + Vector2(20, 17), 0.38, tint, 0, 1, r.size.x - 210.0)
		var words := MenuDraw.lines_of(a[2] if state != 2 else UiText.t("cheevo.broken"), 0.27, r.size.x - 210.0)
		for i in mini(2, words.size()):          # the second line takes all of the rest, smaller when it has to be
			d.text(words[i] if i == 0 else " ".join(words.slice(1)), r.position + Vector2(20, 40 + i * 21), 0.27, MenuDraw.WHITE2 if state != 2 else MenuDraw.GREY, 0, 1, r.size.x - 210.0)
		d.text(UiText.t("cheevo.done") if state == 1 else a[5] if a[5] != "" else str(int(a[3])), r.position + Vector2(r.size.x - 90.0, ROW / 2.0), 0.36, tint, 1, 1, 170)
	if cheevos.list.size() > ROWS:
		var high := ROWS * (ROW + 4.0) - 4.0
		d.rrect(Rect2(b.end.x - 28, y, 5, high), 2.5, Color(0, 0.05, 0.2, 0.35))
		d.rrect(Rect2(b.end.x - 28, y + high * top / cheevos.list.size(), 5, high * ROWS / cheevos.list.size()), 2.5, Color(1, 1, 1, 0.9))
	if cheevos.on and not cheevos.connected() and app.game_running():
		d.text(UiText.t("cheevo.next"), Vector2(V.x / 2.0, b.end.y - 104), 0.32, MenuDraw.GOLD, 1, 1, W - 80.0)


func nav(a: StringName, repeat := false) -> void:
	if cheevos.signed_in() and a in [&"up", &"down"]:
		var was := top
		top = clampi(top + (1 if a == &"down" else -1), 0, maxi(0, cheevos.list.size() - ROWS))
		if top != was:
			UiSound.play("cursor")
			face_part.queue_redraw()
		return
	super.nav(a, repeat)


func _next() -> void:
	if focused() and focused().id == "word" and typed.word != "":
		_sign_in()
	else:
		set_focus(focus + 1)


func _sign_in() -> void:
	if typed.name.strip_edges() == "" or typed.word == "":
		focus_id("name" if typed.name.strip_edges() == "" else "word")
		return
	cheevos.sign_in(typed.name.strip_edges(), typed.word)


## Letters go into the line that is chosen. Tab and the arrow keys move on, Enter signs in.
func grab(e: InputEvent) -> bool:
	var key := e as InputEventKey
	if key == null or not focused() is Field:
		return false
	if key.ctrl_pressed and not key.alt_pressed and key.keycode == KEY_V:
		if key.pressed: _type(DisplayServer.clipboard_get())
		return true
	if key.physical_keycode == KEY_TAB:
		if key.pressed: set_focus((focus + 1) % items.size())
		return true
	if key.physical_keycode == KEY_BACKSPACE:
		if key.pressed: _put(typed[focused().id].left(-1))
		return true
	if key.pressed and key.unicode >= 32:
		_type(char(key.unicode))
		return true
	return not key.pressed and key.keycode >= 32 and key.keycode < KEY_SPECIAL


func _type(more: String) -> void:
	_put((typed[focused().id] + more.replace("\r", "").replace("\n", "").replace("\t", "")).left(LONGEST))


func _put(s: String) -> void:
	typed[focused().id] = s
	if focused().part: focused().part.queue_redraw()


func back() -> void:
	UiSound.play("back")
	app.pop()
