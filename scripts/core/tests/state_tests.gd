extends Node
## Save states with the real game: in the same run, in a new process, from the map, with several players, and everything that must be refused.
## Run: VD_ROM=... res://scripts/core/tests/state_tests.tscn (headless). VD_PART = 0..5: only that part, they do not depend on each other.

var passed := 0
var failed := 0
var p: CorePlayer


## A made-up controller
class Pad extends RefCounted:
	var down := []
	func pads() -> Array[int]: return [0] as Array[int]
	func pad_name(_i: int) -> String: return "USB Gamepad"
	func pad_guid(_i: int) -> String: return "t"
	func pad_info(_i: int) -> Dictionary: return {}
	func changes() -> int: return 1
	func key(_c: int) -> bool: return false
	func button(_i: int, n: int) -> bool: return n in down
	func axis(_i: int, _n: int) -> float: return 0.0
	func rumble(_i: int, _s: float, _t: float) -> void: pass
var pad := Pad.new()


func ok(cond: bool, what: String) -> bool:
	if cond: passed += 1
	else: failed += 1
	print(("ok    " if cond else "FAIL  ") + what)
	return cond


func until(what: Callable, seconds: float) -> bool:
	var end := Time.get_ticks_msec() + int(seconds * 1000.0)
	while not what.call():
		if Time.get_ticks_msec() > end: return false
		await get_tree().process_frame
	return true


func steps(n: int) -> void:
	var to := p.steps_done + n
	await until(func() -> bool: return p.steps_done >= to, n / 60.0 + 10.0)


func st() -> Dictionary: return p.core.get_state() if p.core else {}
func who() -> Vector2:
	var list: Array = st().get("players", [])
	return Vector2(list[0].x, list[0].y) / 4096.0 if not list.is_empty() and list[0].has("x") else Vector2.INF


func open(level: String, players := 0, deluxe := false) -> bool:
	if p: p.stop(); p.queue_free()
	OS.set_environment("VD_LEVEL", level)
	if level == "": OS.unset_environment("VD_LEVEL")
	p = (load("res://scenes/core/core_player.tscn") as PackedScene).instantiate()
	p.autostart = false
	p.deluxe_mode = deluxe
	add_child(p)
	if not p.start(FileAccess.get_file_as_bytes(OS.get_environment("VD_ROM"))): return false
	if not p.start_file(0, players, true): return false
	if not await until(func() -> bool: return st().get("scene") == "map", 40.0): return false
	if level != "":                 # to the right and into the level, whichever it is
		var began := Time.get_ticks_msec()
		var walks := func() -> bool:
			var t := (Time.get_ticks_msec() - began) % 1400
			pad.down = [14] if t < 350 else [1] if t > 700 and t < 800 else []
			return st().get("scene") == "level"
		var there := await until(walks, 40.0)
		pad.down = []
		if not there: return false
	await steps(200)
	return true


## The same moment: what the player sees and what counts
func same(a: Dictionary, b: Dictionary) -> bool:
	for k: String in ["scene", "world", "level", "lives", "coins", "score"]:
		if a.get(k) != b.get(k):
			print("      %s: %s, %s" % [k, a.get(k), b.get(k)])
			return false
	if a.get("time") != b.get("time"): print("      time: %s, %s" % [a.get("time"), b.get("time")])
	return absi(int(a.get("time", 0)) - int(b.get("time", 0))) <= 4096      # one of its seconds


func _ready() -> void:
	CorePlayer.save_file = "user://core/state_test_save.bin"
	SaveStates.folder = "user://core/state_test"
	CoreInput._shared = CoreInput.new()
	CoreInput._shared.start(pad, null)
	var part := OS.get_environment("VD_PART")
	for i in 6:
		if part == "" or part == str(i): await call("_part%d" % i)
	if p: p.stop()
	for n in SaveStates.PLACES + 1:
		for m in ["vanilla", "deluxe"]: SaveStates.remove(m, n)
	print("%d passed, %d failed" % [passed, failed])
	get_tree().quit(1 if failed else 0)


## In the same run, then in a new process that stands in another level
func _part0() -> void:
	if not ok(await open("0,0,0"), "1-1 runs"): return
	var here := st()
	var at := who()
	var bytes := p.save_state()
	ok(bytes.size() > 100000, "a state of %d KB" % (bytes.size() / 1024))
	eq_text(SaveStates.save(bytes, "vanilla", 1, {"place": "World 1-1"}, null), "", "it is on the disk")
	p.set_paused(true)
	await get_tree().create_timer(1.0).timeout
	p.set_paused(false)
	await steps(260)
	ok(int(st().time) < int(here.time) - 5 * 4096, "time goes on: %s, %s" % [here.time, st().time])
	var chip: PackedByteArray = p.core.get_save()
	var took := Time.get_ticks_usec()
	eq_text(str(p.load_state(SaveStates.bytes("vanilla", 1))), "0", "loaded")
	ok(true, "in %.1f ms" % ((Time.get_ticks_usec() - took) / 1000.0))
	await steps(4)
	ok(same(here, st()) and who().distance_to(at) < 3.0, "the same moment again: %s %s, %s %s" % [here.time, at, st().time, who()])
	ok(p.core.get_save() == chip, "the save chip stays as it was")
	await steps(300)
	ok(int(st().time) < int(here.time) - 3 * 4096, "and it goes on from there")
	for i in 12:                    # often and quickly
		if p.load_state(SaveStates.bytes("vanilla", 1)) != 0: ok(false, "load number %d" % i)
		await steps(1 + i * 3)
	ok(same(here, st()), "twelve times one after the other")
	p.set_paused(true)              # from the menu: the clock stood still
	await get_tree().create_timer(1.5).timeout
	eq_text(str(p.load_state(bytes)), "0", "loaded while the game stands still")
	p.set_paused(false)
	var before := Time.get_ticks_msec()
	await steps(30)
	ok(Time.get_ticks_msec() - before < 1500, "and it runs at once: %d ms for 30 steps" % (Time.get_ticks_msec() - before))


func _part4() -> void:
	if not ok(await open("0,0,0"), "1-1 runs"): return
	var here := st()
	var at := who()
	eq_text(SaveStates.save(p.save_state(), "vanilla", 1, {"place": "World 1-1"}, null), "", "it is on the disk")
	if not ok(await open("1,0,0"), "2-1 in a new process"): return
	ok(st().time != here.time, "another level")
	eq_text(str(p.load_state(SaveStates.bytes("vanilla", 1))), "0", "the state of the first process")
	await steps(4)
	ok(same(here, st()) and who().distance_to(at) < 3.0, "1-1, the same moment: %s %s" % [st().time, who()])
	await steps(400)
	ok(p.is_running(), "it runs on for ten seconds")


## The map, and from a level back to it
func _part1() -> void:
	if not ok(await open(""), "the map"): return
	var here := st()
	var bytes := p.save_state()
	ok(bytes.size() > 100000, "a state on the map")
	if not ok(await open("2,0,0"), "3-1"): return
	eq_text(str(p.load_state(bytes)), "0", "from a level to the map")
	await steps(4)
	ok(same(here, st()), "the map: %s" % st().scene)
	await steps(300)
	ok(p.is_running() and st().scene == "map", "it stays there")


## Several players with one picture, the Deluxe mode, and what does not fit together
func _part2() -> void:
	if not ok(await open("0,0,0", 3), "three players in 1-1"): return
	var here := st()
	var bytes := p.save_state()
	ok(bytes.size() > 100000, "a state with three players")
	await steps(300)
	eq_text(str(p.load_state(bytes)), "0", "loaded")
	await steps(4)
	ok(same(here, st()) and st().players.size() == here.players.size(), "the same moment, %d players" % st().players.size())
	if not ok(await open("0,0,0"), "one player"): return
	eq_text(str(p.load_state(bytes)), "7", "a state of three players does not fit to a game for one")
	await steps(30)
	ok(p.is_running(), "and that game goes on")


## A new file begins at Peach's castle when the menu asks for it, and ends on the map of World 1 by itself
func _opening() -> void:
	if p: p.stop(); p.queue_free()
	OS.unset_environment("VD_LEVEL")
	p = (load("res://scenes/core/core_player.tscn") as PackedScene).instantiate()
	p.autostart = false
	p.opening = true
	add_child(p)
	ok(p.start(FileAccess.get_file_as_bytes(OS.get_environment("VD_ROM"))) and p.start_file(0, 0, true), "a new file starts")
	ok(await until(func() -> bool: return st().get("scene") == "intro", 20.0) and st().get("sub") == "none", "the opening, without a menu on the lower screen")
	var from := p.steps_done
	ok(await until(func() -> bool: return st().get("scene") == "map", 45.0) and p.steps_done - from > 1200, "all of it (%d steps), then the map" % (p.steps_done - from))
	ok(int(st().get("world", -1)) == 0, "of World 1")


func _part5() -> void:
	await _opening()
	if not ok(await open("0,0,0", 0, true), "the Deluxe mode"): return
	var deluxe := p.save_state()
	await steps(200)
	eq_text(str(p.load_state(deluxe)), "0", "a state in the Deluxe mode")
	await steps(200)
	ok(p.is_running(), "it goes on")


## Files that are damaged, from another PC, from another version
func _part3() -> void:
	if not ok(await open("0,0,0"), "1-1 runs"): return
	var bytes := p.save_state()
	SaveStates.save(bytes, "vanilla", 2, {"place": "World 1-1"}, Image.create(64, 36, false, Image.FORMAT_RGB8))
	var look := SaveStates.look("vanilla", 2)
	ok(look.get("place") == "World 1-1" and look.fits and look.picture != null, "what the menu shows of it")
	ok(SaveStates.look("vanilla", 3).is_empty() and SaveStates.look("deluxe", 2).is_empty(), "the other places are empty")
	ok(SaveStates.bytes("vanilla", 2) == bytes, "the same bytes come back")
	var file := SaveStates.path("vanilla", 2)
	var whole := FileAccess.get_file_as_bytes(file)
	for at: int in [0, 9, 40, whole.size() / 2, whole.size() - 1]:
		var bad := whole.duplicate()
		bad[at] ^= 1
		var f := FileAccess.open(file, FileAccess.WRITE); f.store_buffer(bad); f.close()
		ok(SaveStates.bytes("vanilla", 2).is_empty() and SaveStates.look("vanilla", 2).has("damaged"), "one bit at %d is different: not opened" % at)
	var f := FileAccess.open(file, FileAccess.WRITE); f.store_buffer(whole.slice(0, whole.size() / 3)); f.close()
	ok(SaveStates.bytes("vanilla", 2).is_empty(), "only a third of the file: not opened")
	f = FileAccess.open(file, FileAccess.WRITE); f.store_buffer(whole); f.close()
	ok(SaveStates.bytes("vanilla", 2) == bytes, "the whole file is fine again")
	DirAccess.remove_absolute(SaveStates.folder + "/key")
	ok(SaveStates.bytes("vanilla", 2).is_empty(), "a file of another PC: not opened")
	eq_text(str(p.load_state(PackedByteArray([1, 2, 3]))), "4", "three bytes")
	var other := bytes.duplicate()
	other[20] ^= 1                  # the number of the program that made it
	eq_text(str(p.load_state(other)), "5", "another version")
	other = bytes.duplicate()
	other[bytes.size() / 2] ^= 1
	eq_text(str(p.load_state(other)), "4", "damaged on the way")
	await steps(60)
	ok(p.is_running(), "the game goes on after all of that")


func eq_text(a: String, b: String, what: String) -> void: ok(a == b, what + ("" if a == b else ": %s, not %s" % [a, b]))
