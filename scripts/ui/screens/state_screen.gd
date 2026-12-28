class_name StateScreen
extends UiScreen
## Save states: eight places with a small picture of the moment. A place that is empty takes the game as it is now. One that is used
## asks what to do. Opened from the menu over the game; F5 and F7 use the first place without a menu (UiApp).

const ACROSS := 4
const QUICK := 1                 # the place of F5 and F7


## A place as a button: its picture, and below it where and when.
class Card extends UiItem:
	var info := {}
	var number := 1

	func draw(d: MenuDraw, focused: bool) -> void:
		var r := Rect2(Vector2.ZERO, rect.size)
		d.card(r, 16, focused)
		var pic := Rect2(10, 10, r.size.x - 20, (r.size.x - 20) * 9.0 / 16.0)
		if info.get("picture"): d.photo(info.picture, pic, 9.0)
		else: d.rrect(pic, 9.0, Color(0, 0, 0, 0.35))
		if info.is_empty() or info.has("damaged"):
			d.text(UiText.t("state.empty" if info.is_empty() else "state.unusable"), pic.get_center(), 0.36, MenuDraw.WHITE2, 1, 1, pic.size.x - 12.0)
		elif not info.fits:
			d.rrect(pic, 9.0, Color(0, 0, 0, 0.55))
			d.text(UiText.t("state.old") % str(info.version), pic.get_center(), 0.32, MenuDraw.WHITE2, 1, 1, pic.size.x - 12.0)
		var name := "%d  %s" % [number, str(info.get("place", ""))]
		if number == QUICK and info.is_empty(): name = "%d  %s" % [number, UiText.t("state.quick")]
		d.text(name, Vector2(14, pic.end.y + 22.0), 0.34, MenuDraw.WHITE2, 0, 1, r.size.x - 28.0)
		if info.has("time"): d.text(StateScreen.when(int(info.time)), Vector2(14, pic.end.y + 46.0), 0.28, MenuDraw.WHITE2, 0, 1, r.size.x - 28.0)


static func when(unix: int) -> String:
	var bias: int = Time.get_time_zone_from_system().bias
	return Time.get_datetime_string_from_unix_time(unix + bias * 60, true).left(16)


func build() -> void:
	title = UiText.t("pause.states")
	for n in SaveStates.PLACES:
		var c := Card.new()
		c.id = "place%d" % (n + 1)
		c.number = n + 1
		c.press = take.bind(n + 1)
		add(c)
	prompts = [["updown", "select"], ["accept", "ok"], ["back", "back"]]
	read()


func read() -> void:
	for c: Card in items:
		c.info = SaveStates.look(app.mode_now, c.number)
		c.label = str(c.info.get("time", "")) + str(c.info.get("fits", ""))      # another label: it is drawn again
		c.enabled = true


func place() -> void:
	var gap := 20.0
	var w := minf((V.x - 2.0 * MenuDraw.M - gap * (ACROSS - 1)) / ACROSS, 268.0)
	var h := (w - 20.0) * 9.0 / 16.0 + 72.0
	var left := (V.x - w * ACROSS - gap * (ACROSS - 1)) / 2.0
	for n in items.size(): items[n].rect = Rect2(left + (n % ACROSS) * (w + gap), y0() + 124.0 + n / ACROSS * (h + gap), w, h)


func paint(d: MenuDraw) -> void:
	d.text(UiText.t("state.hint"), Vector2(V.x / 2.0, y0() + 603), 0.34, MenuDraw.WHITE2, 1, 1, V.x - 120.0)


func take(n: int) -> void:
	var info := (items[n - 1] as Card).info
	if info.is_empty(): return _keep(n)
	var list := []
	if info.get("fits", false): list.append([UiText.t("state.load"), Color8(70, 180, 40), func(): app.load_state(n)])
	list.append([UiText.t("state.over"), Color8(40, 120, 220), _keep.bind(n)])
	list.append([UiText.t("state.delete"), Color8(210, 60, 60), func(): SaveStates.remove(app.mode_now, n); read()])
	list.append([UiText.t("back"), Color8(90, 90, 100), Callable()])
	var words := str(info.get("place", "")) + "\n" + when(int(info.time)) if info.has("time") else UiText.t("state.damaged")
	if info.has("time") and not info.get("fits", false): words += "\n" + UiText.t("state.version")
	app.push(AskScreen.choose(words, list, 0, UiText.t("state.place") % n))


func _keep(n: int) -> void:
	var wrong: String = app.save_state(n)
	read()
	if wrong != "": app.push(AskScreen.tell(UiText.t(wrong)))


func back() -> void:
	UiSound.play("back")
	app.pop()
