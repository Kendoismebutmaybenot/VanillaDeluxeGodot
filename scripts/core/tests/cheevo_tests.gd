extends Node
## Achievements as players use them, with the real game and a MADE-UP server on this PC (core/achievements/tests/fake_server.py).
## No account of retroachievements.org is used and nothing leaves this PC.
## Run: tools/achievements/test_players.py --rom ROM --engine ENGINE --work FOLDER, which starts the server and this scene.

var passed := 0
var failed := 0
var app: UiApp
var said: Array[String] = []
var folder := OS.get_environment("VD_OUT")


func ok(cond: bool, what: String) -> bool:
	if cond: passed += 1
	else: failed += 1
	tell(("ok    " if cond else "FAIL  ") + what)
	return cond


var _file: FileAccess
func tell(text: String) -> void:            # also into a file, where it can be read while the test runs
	print(text)
	if _file == null: _file = FileAccess.open(folder + "/result.txt", FileAccess.WRITE)
	_file.store_line(text)
	_file.flush()


func wait(s: float) -> void: await get_tree().create_timer(s).timeout


func until(what: Callable, seconds: float) -> bool:
	var end := Time.get_ticks_msec() + int(seconds * 1000.0)
	while not what.call():
		if Time.get_ticks_msec() > end: return false
		await get_tree().process_frame
	return true


func ask(path: String) -> Variant:
	var h := HTTPRequest.new()
	add_child(h)
	h.request(Cheevos.host() + path)
	var r: Array = await h.request_completed
	h.queue_free()
	return JSON.parse_string((r[3] as PackedByteArray).get_string_from_utf8())


## A made-up controller, read by the engine side like a PlayStation or Switch one
class Pad extends RefCounted:
	var down := -1
	func pads() -> Array[int]: return [0] as Array[int]
	func pad_name(_i: int) -> String: return "USB Gamepad"
	func pad_guid(_i: int) -> String: return "t"
	func pad_info(_i: int) -> Dictionary: return {}
	func changes() -> int: return 1
	func key(_c: int) -> bool: return false
	func button(_i: int, n: int) -> bool: return n == down
	func axis(_i: int, _n: int) -> float: return 0.0
	func rumble(_i: int, _s: float, _t: float) -> void: pass
var pad := Pad.new()


func press(button: int, seconds: float) -> void:
	pad.down = button
	await wait(seconds)
	pad.down = -1
	await wait(0.25)


func write(text: String) -> void:
	for i in text.length():
		var e := InputEventKey.new()
		e.unicode = text.unicode_at(i)
		e.pressed = true
		app.top().grab(e)


## The page, as a player fills it in
func sign_in(name: String, password: String) -> void:
	app.push(CheevoScreen.make(app.cheevos))
	var page := app.top() as CheevoScreen
	await wait(0.2)
	page.focus_id("name")
	page._put("")
	write(name)
	page.nav(&"down")
	write(password)
	page.nav(&"accept")
	await until(func() -> bool: return not app.cheevos.busy, 10.0)
	await wait(0.2)


func close_page() -> void:
	if app.top() is CheevoScreen: app.top().back()
	await get_tree().process_frame


func kind() -> int: return int(app.view.game.state().get("kind", -1)) if app.view.game else -2


func earned() -> Array:
	var out := app.cheevos.list.filter(func(a: Array) -> bool: return int(a[4]) == 1).map(func(a: Array) -> int: return int(a[0]))
	out.sort()
	return out


## Starts a file and walks into 1-1. Ends in the level.
func play(file: int, who := 0, mode := "vanilla") -> bool:
	app.start_file(mode, file, who)
	return await walk()


func walk() -> bool:
	if not await until(func() -> bool: return kind() == 9, 40.0): return false
	await wait(2.0)
	for n in 12:
		await press(JOY_BUTTON_DPAD_RIGHT, 0.15)
		await wait(0.6)
		await press(JOY_BUTTON_B, 0.15)             # A on the DS
		if await until(func() -> bool: return kind() in [13, 3], 1.5): break
	if not await until(func() -> bool: return kind() == 3, 25.0):
		tell("      stands at kind %d" % kind())
		return false
	await wait(2.5)
	await press(JOY_BUTTON_DPAD_RIGHT, 2.0)
	await wait(1.5)
	return true


func leave() -> void:
	app.leave_game()
	await wait(0.5)


func fresh_program() -> void:          # the program is closed and opened again: only what is on the disk stays
	if app:
		app.queue_free()
		await wait(0.3)
	said.clear()
	UiSettings.values = UiSettings.DEFAULTS.duplicate(true)
	UiSettings.values.look = UiStyles.NEW_UI
	UiStyles.dress()
	app = UiApp.new()
	app.skip_start = true
	get_tree().root.add_child.call_deferred(app)
	await wait(0.3)
	app.cheevos.note.connect(func(t: String) -> void: said.append(t))
	app.show_only(MainMenu.at_state(MainMenu.S.GAME))


func _ready() -> void:
	if not Cheevos.host().begins_with("http://127.0.0.1:"):
		print("no made-up server: set VD_RA_HOST. This test never talks to the real one")
		get_tree().quit(2)
		return
	UiSettings.path = folder + "/settings.json"
	RomCheck.keep_path = folder + "/nsmb.nds"
	SaveVault.folder = folder + "/saves"
	CoreProfile.folder = folder + "/controls"
	CoreOptions.settings_file = folder + "/core.cfg"
	Cheevos.path = folder + "/achievements.json"
	DirAccess.copy_absolute(OS.get_environment("VD_ROM"), RomCheck.keep_path)
	RomStore.load_rom_path(OS.get_environment("VD_ROM"))
	CoreInput._shared = CoreInput.new()
	CoreInput._shared.start(pad, null)
	tell("MADE-UP SERVER at " + Cheevos.host())
	await _run()
	tell("%d passed, %d failed" % [passed, failed])
	if app.view.game: await leave()
	get_tree().quit(1 if failed else 0)


func _run() -> void:
	# Nobody is signed in
	await fresh_program()
	ok(not app.cheevos.on and not app.cheevos.signed_in(), "off until somebody signs in")
	ok(await play(0), "a game without an account runs")
	ok(not app.cheevos.connected() and (await ask("/log")).is_empty(), "and nothing was sent to anybody")
	await leave()

	# Wrong password, no network, then the right one
	await sign_in("anna", "wrong")
	ok(app.cheevos.trouble == "cheevo.wrong" and not app.cheevos.signed_in(), "a wrong password is refused, and the page says so")
	await close_page()
	await ask("/control?down=1")
	await sign_in("anna", "first password")
	ok(app.cheevos.trouble == "cheevo.offline" and not app.cheevos.signed_in(), "without a network the page says that the site cannot be reached")
	await close_page()
	await ask("/control?down=0")
	await sign_in("anna", "first password")
	ok(app.cheevos.signed_in() and app.cheevos.shown == "Anna" and app.cheevos.on, "Anna signs in")
	ok((app.top() as CheevoScreen).typed.word == "", "the password is forgotten")
	await close_page()
	var kept := FileAccess.get_file_as_string(Cheevos.path)
	ok(kept.contains("token") and not kept.contains("first password"), "her token is kept, her password is not")

	# Anna plays
	ok(await play(0), "Anna plays 1-1")
	if OS.get_environment("RA_TALK") != "": tell("%s %s %s %s" % [app.cheevos.list, app.cheevos.game, app.cheevos.trouble, said])
	ok(await until(func() -> bool: return earned() == [1, 2, 3], 10.0), "she earns three: %s" % [earned()])
	ok(app.cheevos.list.size() == 7 and app.cheevos.list.filter(func(a: Array) -> bool: return int(a[4]) == 2).map(func(a: Array) -> int: return int(a[0])) == [4], "the impossible one is marked in the list")
	ok(app.cheevos.list.any(func(a: Array) -> bool: return int(a[0]) == 5 and a[5].contains("/")), "the long one shows how far she is")
	await until(func() -> bool: return said.size() >= 4, 25.0)
	ok(said.filter(func(t: String) -> bool: return t.begins_with("Achievement: ")).size() == 3, "a note for each: %s" % [said])

	# Two starts in a row: nothing twice
	app.leave_game()
	var before := (await ask("/log") as Array).filter(func(q: Dictionary) -> bool: return q.get("r") == "awardachievement").size()
	ok(await play(0) and await play(0), "two starts in a row")
	ok(await until(func() -> bool: return earned() == [1, 2, 3], 10.0), "she still has her three")
	ok((await ask("/log") as Array).filter(func(q: Dictionary) -> bool: return q.get("r") == "awardachievement").size() == before, "and none is sent again")
	await leave()

	# The program is closed and opened again
	await fresh_program()
	ok(app.cheevos.on and app.cheevos.shown == "Anna" and earned() == [1, 2, 3], "after a restart of the program she is still signed in, with her list")

	# Ben takes over
	app.cheevos.sign_out()
	ok(not FileAccess.file_exists(Cheevos.path) and app.cheevos.list.is_empty() and not app.cheevos.on, "Anna signs out: nothing of her stays on this PC")
	await sign_in("ben", "p&ss=w%rd ü")
	await close_page()
	ok(app.cheevos.shown == "Ben" and earned().is_empty(), "Ben signs in, with a password full of special letters, and has nothing yet")

	# The network goes away while he plays, and comes back
	app.start_file("vanilla", 1, 0)
	ok(await until(func() -> bool: return app.cheevos.list.size() == 7, 20.0), "his list arrives")
	await ask("/control?down=1")
	ok(await walk(), "he goes into 1-1 without a network")
	ok(await until(func() -> bool: return said.any(func(t: String) -> bool: return t.begins_with("No connection")), 60.0), "he earns one without a network, and a note says that it waits")
	await ask("/control?down=0")
	ok(await until(func() -> bool: return said.any(func(t: String) -> bool: return t.contains("have arrived")), 120.0), "it arrives when the network is back")
	var server: Dictionary = JSON.parse_string(FileAccess.get_file_as_string(folder + "/state.json"))
	ok(server.earned.ben.has("2") and server.earned.anna.size() == 3, "the server has it under his name, and Anna's are untouched")
	await leave()

	# Started without a network: it signs in by itself later
	await ask("/control?down=1")
	await fresh_program()
	app.start_file("vanilla", 1, 0)
	ok(await until(func() -> bool: return app.cheevos.trouble == "cheevo.offline", 20.0) and kind() != -2, "a start without a network: the game runs, and a note says why nothing counts")
	await ask("/control?down=0")
	ok(await until(func() -> bool: return app.cheevos.trouble == "" and not app.cheevos.game.is_empty(), 60.0), "it signs in by itself when the network is back")
	await leave()

	# Several players and Deluxe never count
	await ask("/control?forget=1")
	ok(await play(2, 2), "two players on this PC play 1-1")
	await leave()
	ok(await play(0, 0, "deluxe"), "a Deluxe file with the new power-ups")
	ok(not app.cheevos.connected(), "it is not connected at all")
	await leave()
	ok((await ask("/log") as Array).filter(func(q: Dictionary) -> bool: return q.get("r") == "awardachievement").is_empty(), "nothing was earned with two players or in Deluxe")

	# His token is not good any more
	await ask("/control?revoke=ben")
	app.start_file("vanilla", 1, 0)
	ok(await until(func() -> bool: return app.cheevos.trouble == "cheevo.again", 20.0), "a token that is not good any more: he is asked to sign in again")
	ok(not app.cheevos.on and not app.cheevos.signed_in() and app.cheevos.user == "ben" or app.cheevos.user == "Ben", "his name is still there, the token is gone")
	ok(await until(func() -> bool: return kind() == 9, 40.0), "the game itself goes on")
	await leave()

	# Cora, and Anna again: everybody has his own
	app.cheevos.sign_out()
	await sign_in("cora", "third")
	await close_page()
	ok(app.cheevos.shown == "Cora" and await play(2), "Cora plays")
	ok(await until(func() -> bool: return earned() == [1, 2, 3], 10.0), "she earns hers: %s" % [earned()])
	await leave()
	app.start_minigames(1)
	ok(await until(func() -> bool: return 6 in earned(), 60.0), "the minigames alone count, too: %s" % [earned()])
	await leave()
	app.start_minigames(2)
	await wait(6.0)
	await leave()
	app.play_mode("vanilla")
	ok(await until(func() -> bool: return 7 in earned(), 60.0), "and a game that begins with the title of the DS, as in the Original styles: %s" % [earned()])
	app.cheevos.set_on(false)
	ok(not app.cheevos.connected() and app.cheevos.signed_in(), "switched off in the middle of the game, still signed in")
	await leave()
	await ask("/control?forget=1")
	ok(await play(2) and (await ask("/log") as Array).is_empty(), "switched off nothing is sent")
	await leave()
	app.cheevos.sign_out()
	await sign_in("anna", "first password")
	await close_page()
	app.start_file("vanilla", 0, 0)
	ok(await until(func() -> bool: return earned() == [1, 2, 3], 20.0), "Anna is back, and her three come from the server")
	await leave()

	# The site does not accept the game file, as the real one with the USA version in December 2026
	await ask("/control?refuse=1")
	app.start_file("vanilla", 0, 0)
	ok(await until(func() -> bool: return app.cheevos.trouble == "cheevo.refused", 20.0) and app.cheevos.list.is_empty(), "a file that is not accepted: Anna is told, and there is no made-up achievement in her list")
	await leave()
	app.cheevos.sign_out()
	app.cheevos.site = Cheevos.Site.UNKNOWN
	app.push(CheevoScreen.make(app.cheevos))
	ok(await until(func() -> bool: return app.cheevos.trouble == "cheevo.refused", 10.0), "without an account the page says so, too")
	ok((app.top() as CheevoScreen).items.map(func(i) -> String: return i.id) == ["back"], "and asks for no password")
	await close_page()
	await ask("/control?refuse=0")
	app.cheevos.site = Cheevos.Site.UNKNOWN
	await sign_in("anna", "first password")
	ok(app.cheevos.signed_in() and app.cheevos.site == Cheevos.Site.ACCEPTS and app.cheevos.trouble == "", "as soon as the site accepts the file, signing in works by itself")
	await close_page()

	# What the server saw all the time
	var list: Array = await ask("/log")
	ok(list.all(func(q: Dictionary) -> bool: return RegEx.create_from_string("^VanillaDeluxe/[0-9.]+ \\([^)/]+\\) rcheevos/[0-9.]+$").search(q.agent) != null), "one honest user agent: %s" % list[0].agent)
	ok(list.all(func(q: Dictionary) -> bool: return q.agent == list[0].agent), "the same for every request")
