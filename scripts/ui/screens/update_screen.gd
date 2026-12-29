class_name UpdateScreen
extends AskScreen
## The new version is loaded, checked and put in the place of this one (Updater): how far it is, and Cancel. Then the game starts again.

const BAR := 18.0

var _work := Updater.new()
var _version := ""
var _release := {}
var _shown := -1.0
var _busy := false


static func make(release: Dictionary) -> UpdateScreen:
	var s := UpdateScreen.new()
	s._release = release
	s._version = str(release.get("tag_name", "")).trim_prefix("v")
	s.head = "Vanilla Deluxe " + s._version
	s.text = UiText.t("update.load") % [0, 0]
	s.choices = [[UiText.t("cancel"), Color8(90, 90, 100), Callable()]]
	return s


func build() -> void:
	wall = false
	add_child(_work)
	add(UiItem.make("choice0", choices[0][0], choices[0][1], back))
	_work.begin(_release)


func lively() -> bool: return true


func back() -> void:
	if _busy: return
	UiSound.play("back")
	_work.stop()


func paint(d: MenuDraw) -> void:
	super(d)
	var b := _box()
	var r := Rect2(b.position.x + 60.0, b.end.y - 128.0, b.size.x - 120.0, BAR)
	d.fill(r, BAR / 2.0, [[0.0, Color(0, 0.03, 0.12, 0.6)], [1.0, Color(0, 0.03, 0.12, 0.6)]])
	var full := Rect2(r.position, Vector2(maxf(BAR, r.size.x * _work.progress()), BAR))
	d.fill(full, BAR / 2.0, [[0.0, Color8(130, 230, 90)], [1.0, Color8(60, 170, 40)]])
	d.line(r, BAR / 2.0, 2.0, Color(1, 1, 1, 0.8), Color(1, 1, 1, 0.8))


func _box() -> Rect2:               # with room for the bar
	var b := super()
	return Rect2(b.position.x, b.position.y - 20.0, b.size.x, b.size.y + 40.0)


func _process(delta: float) -> void:
	super(delta)
	if app == null or app.top() != self: return
	match _work.state:
		Updater.LOADING: _say(UiText.t("update.load") % [_work.bytes() / 1000000, maxi(_work.size / 1000000, 1)])
		Updater.CHECKING: _say(UiText.t("update.check"))
		Updater.READY:
			if _busy: return
			_busy = true
			var stuck: String = await app.install(_work)
			if stuck != "": _end(UiText.t("update.locked") % stuck)
		Updater.FAILED: _end(UiText.t(_work.problem) if _work.problem != "" else "")


func _say(words: String) -> void:
	if words == text and absf(_work.progress() - _shown) < 0.004: return
	text = words
	_shown = _work.progress()
	place()
	face_part.queue_redraw()


## words: what went wrong, "" = the player stopped it. The page of the download stays a way out.
func _end(words: String) -> void:
	app.pop()
	if words == "": return
	app.push(AskScreen.choose(words + "\n" + UiText.t("update.nothing"), [
		[UiText.t("ok"), Color8(70, 180, 40), Callable()],
		[UiText.t("update.page"), Color8(40, 120, 220), NewVersion.open]], 0, head))
