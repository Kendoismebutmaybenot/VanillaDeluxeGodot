class_name PauseScreen
extends UiScreen
## The menu of this port, over the running game: it stops the core from stepping while it is open. In the Original styles the menu of the DS
## (Start) is there beside it. In the others Start opens this one, and what only the DS menu had is in it: back to the map, and saving.


const ROW := 66.0
var row := ROW
var note := 0.0                  # height of the line above the window, with others in the game


func build() -> void:
	wall = false
	var ds := UiStyles.is_ds(UiStyles.now())
	var open: OpenPlay = app.open_play
	var leave := UiText.t("pause.leave.open" if open.company() else "pause.leave.online" if app.online_with else "pause.leave")
	var list := [["resume", Color8(70, 180, 40), func(): app.resume()], ["look", Color8(220, 120, 40), func(): app.push(StyleScreen.make())],
			["options", Color8(110, 90, 210), func(): app.push(MainMenu.options())], ["controls", Color8(40, 160, 90), func(): app.push(MainMenu.controls())],
			["bug", Color8(210, 60, 60), func(): app.report_bug()],
			["menu", Color8(40, 150, 160), func(): _sure(leave, app.leave_game)],
			["quit", Color8(90, 90, 100), func(): _sure(leave, app.quit)]]
	if ds:              # its title has no way to what the DS game did not have: Deluxe mode, co-op, online
		list[5][0] = "front"
		if app.online_with == null: list.insert(2, ["modes", Color8(40, 120, 220), func(): app.push(MainMenu.modes())])
	if app.one_menu():
		if app.view.st.may & 1: list.insert(1, ["map", Color8(40, 120, 220), func(): _sure(UiText.t("pause.map.sure"), _ask.bind(CoreDsOptions.Wish.TO_MAP))])
		if app.view.st.may & 2: list.insert(1, ["save", Color8(40, 120, 220), _ask.bind(CoreDsOptions.Wish.SAVE)])
	if app.view.st.scene in ["level", "map"] and open.why_not() == "" and not open.is_guest():
		list.insert(1, ["join", Color8(30, 150, 110), func(): app.push(JoinScreen.new())])
	if app.can_states(): list.insert(1, ["states", Color8(200, 150, 20), func(): app.push(StateScreen.new())])
	if app.online_with or open.company(): note = 52.0
	row = minf(ROW, (MenuDraw.H - 106.0 - 136.0 - note) / list.size())      # the line of the buttons below stays free, also in a 16:10 window
	for e in list:
		add(UiItem.make(e[0], UiText.t("pause." + e[0]), e[1], e[2]))
	prompts = [["updown", "select"], ["accept", "ok"], ["back", "pause.resume"]]
	opened()


## The game does it as soon as it runs again.
func _ask(what: CoreDsOptions.Wish) -> void:
	CoreDsOptions.ask(what)
	app.resume()


## At the title there is nothing to lose.
func _sure(question: String, act: Callable) -> void:
	if app.at_title() and app.online_with == null: act.call()
	else: app.push(AskScreen.ask(question, act))


func opened() -> void:
	item("look").label = UiText.t("pause.look") + ": " + UiStyles.title(UiStyles.now())
	if item("join"): item("join").label = UiText.t("pause.join") + ": " + UiText.t(JoinScreen.NAMES[clampi(app.open_play.who, 0, 2)])


func _top() -> float:
	return maxf(V.y / 2.0 - (items.size() * row + 106.0) / 2.0 - 14.0, 8.0 + note)


func place() -> void:
	var most := minf(52.0, row - 6.0)                                   # many rows: lower buttons
	var high := minf(44.0, most - 4.0) if UiStyles.now() == UiStyles.WIIU else most      # its buttons are drawn a little larger than their place
	for n in items.size():
		items[n].rect = Rect2(V.x / 2.0 - 220.0, _top() + 88.0 + n * row + (52.0 - high) / 2.0, 440, high)
		items[n].scale = 0.5 * clampf(high / 42.0, 0.7, 1.0)


func paint(d: MenuDraw) -> void:
	var e := ease_out(now / 0.16)
	d.rect(Rect2(Vector2.ZERO, V), Color(0, 0.02, 0.08, 0.5 * e))
	var b := Rect2(V.x / 2.0 - 262.0, _top(), 524, items.size() * row + 106.0)
	d.window(b)
	if note > 0.0:
		d.info(UiText.t("pause.online"), Rect2(V.x / 2.0 - 260.0, b.position.y - 52.0, 520, 44), 0.34, MenuDraw.GOLD)
	d.text(UiText.t("pause.title"), Vector2(V.x / 2.0, b.position.y + 48.0), 0.76, MenuDraw.ORANGE, 1, 1)


func back() -> void:
	UiSound.play("pause")
	app.resume()
