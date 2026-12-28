class_name JoinScreen
extends UiScreen
## "Who Can Join Me?" in the menu over the game: nobody, friends with the code, or anyone. And who is here now: the host can send somebody
## home and keep him away.

const ROWS := 3                  # so many players can be with him
const NAMES := ["join.0", "join.1", "join.2"]
const TINTS := [Color8(90, 90, 100), Color8(40, 120, 220), Color8(70, 180, 40)]


## One of the three, the chosen one with a hook.
class Choice extends UiItem:
	var chosen := false
	func draw(d: MenuDraw, focused: bool) -> void:
		d.button(label.trim_suffix(" "), color, Rect2(Vector2.ZERO, rect.size), focused, scale, "", enabled)
		if chosen: d.icon("check", Vector2(rect.size.x - 44.0, rect.size.y / 2.0), 38)


var open: OpenPlay
var _was := ""


func build() -> void:
	open = app.open_play
	title = UiText.t("join.title")
	for n in 3:
		var c := Choice.new()
		c.id = "who%d" % n
		c.color = TINTS[n]
		c.scale = 0.56
		c.press = _choose.bind(n)
		add(c)
	add(UiItem.make("rivals", "", Color8(200, 60, 60), _rivals))
	add(UiItem.make("copy", UiText.t("join.copy"), Color8(110, 90, 210), _copy))
	for n in ROWS: add(UiItem.make("guest%d" % n, "", Color8(40, 90, 160), _ask.bind(n)))
	prompts = [["updown", "select"], ["accept", "ok"], ["back", "back"]]
	_fresh()


func first_focus() -> int: return clampi(open.who, 0, 2)


## What the page shows now, in the buttons.
func _fresh() -> void:
	for n in 3:
		var c: Choice = item("who%d" % n)
		c.chosen = open.who == n
		c.label = UiText.t(NAMES[n]) + (" " if c.chosen else "")        # another label: it is drawn again
	item("rivals").label = UiText.t("join.rivals") + ": " + UiText.t("on" if UiSettings.num("rivals") == 1 else "off")
	var list := open.others()
	for n in ROWS: item("guest%d" % n).label = (list[n].name + (" (%s)" % UiText.t("join.rival") if list[n].rival else "")) if n < list.size() else ""
	place()
	face_part.queue_redraw()


func place() -> void:
	var y := _panel().position.y
	for n in 3: item("who%d" % n).rect = Rect2(MenuDraw.M, y + n * 80.0, 470, 68)
	item("rivals").rect = Rect2(MenuDraw.M, y + 262.0, 470, 60) if open.who == OpenPlay.ANYONE else Rect2()
	var p := _panel()
	item("copy").rect = Rect2(p.end.x - 200.0, p.position.y + 110.0, 170, 48) if _code() != "" else Rect2()
	for n in ROWS:
		var i := item("guest%d" % n)
		i.scale = 0.42
		i.rect = Rect2(p.position.x + 30.0, p.position.y + 210.0 + n * 50.0, p.size.x - 60.0, 42) if i.label != "" else Rect2()
	if focused() and not can_focus(focused()): focus = first_focus()


func _code() -> String: return open.code() if open.who > OpenPlay.NOBODY else ""
func _panel() -> Rect2: return Rect2(V.x - MenuDraw.M - 640.0, y0() + MenuDraw.BAND_T, 640.0, 362.0)


func paint(d: MenuDraw) -> void:
	var p := _panel()
	d.window(p)
	d.text_box(UiText.t("join.%d.help" % clampi(open.who, 0, 2)), p.position + Vector2(34, 16), MenuDraw.whole(0.35), p.size.x - 68.0, 30.0, MenuDraw.WHITE2, 0)
	if _code() != "":
		d.text(UiText.t("online.code"), p.position + Vector2(34, 134), MenuDraw.whole(0.36), MenuDraw.WHITE2, 0, 1, 180)
		d.text(" ".join(_code().split("")), p.position + Vector2(210, 134), 0.62, MenuDraw.GOLD, 0, 1, 205)
	d.text(UiText.t("join.here"), p.position + Vector2(34, 180), 0.4, MenuDraw.ORANGE, 0, 1)
	if open.others().is_empty(): d.text(UiText.t("join.alone"), p.position + Vector2(34, 226), MenuDraw.whole(0.36), MenuDraw.WHITE2, 0, 1, p.size.x - 68.0)


func animate() -> void:
	var now_shown := str([open.who, _code(), open.others().map(func(o: Dictionary) -> Array: return [o.name, o.rival]), UiSettings.num("rivals")])
	if now_shown != _was:
		_was = now_shown
		_fresh()
	super()


func _choose(n: int) -> void:
	if n == OpenPlay.ANYONE: OpenPlay.ask_first(app, func() -> void: open.choose(n))
	else: open.choose(n)


func _rivals() -> void:
	open.let_rivals(UiSettings.num("rivals") == 0)
	if UiSettings.num("rivals") == 1: app.push(AskScreen.tell(UiText.t("join.rivals.help")))


func _copy() -> void:
	if DisplayServer.has_feature(DisplayServer.FEATURE_CLIPBOARD): DisplayServer.clipboard_set(open.code())
	app.toast(UiText.t("online.copied"))


func _ask(n: int) -> void:
	var list := open.others()
	if n >= list.size(): return
	var seat: int = list[n].seat
	app.push(AskScreen.choose(UiText.t("join.guest") % list[n].name, [
		[UiText.t("join.home"), Color8(220, 120, 40), open.send_home.bind(seat)],
		[UiText.t("join.block"), Color8(210, 50, 45), open.send_home.bind(seat, true)],
		[UiText.t("back"), Color8(90, 90, 100), Callable()]], 2))


func back() -> void:
	UiSettings.save_file()
	UiSound.play("back")
	app.pop()
