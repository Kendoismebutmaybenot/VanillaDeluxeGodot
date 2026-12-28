class_name Cheevos
extends Node
## RetroAchievements in the original game, casual mode only. The achievements themselves are looked after inside the game program
## (core/achievements/achievements.h). This node signs in, carries the requests of the game to retroachievements.org and back,
## and keeps the name and the token of the player in user://achievements.json. The password is sent once and never kept.
##
## Off until the player signs in. It is only connected to a game for one player in the original mode.

signal changed                          # something to show in the menu is different
signal note(text: String)               # for the short message over the game

enum Tell { ON = 1, OFF, LOGIN_PASSWORD, LOGIN_TOKEN, LOGOUT, ANSWER, LIST }     # RA_* in core/achievements/achievements.h

enum Site { UNKNOWN, ACCEPTS, REFUSES }

## Closed for players until an achievement was really earned on the real site. The set is made for the European version. The site allowed
## this game to use it, and its conditions are translated: docs/ACHIEVEMENTS.md. Tests with a server on this PC work all the time.
const OPEN := false
const TRY := "--try-achievements"       # start the program with -- --try-achievements

const HOST := "https://retroachievements.org"
const EUROPE := "157223a8b0b6df3c0d0ca85980d3a443"   # what the site calls the version its set is made for, see core/achievements/achievements.cpp
const REFUSED_FROM := 1000000000        # numbers of files the site knows but does not accept
const LIBRARY := "rcheevos/12.5"        # what rcheevos calls itself, for the sign-in before a game runs. The same is sent all the time
const WAIT := 30.0                      # seconds for one request
const AGAIN := 20.0                      # seconds until the next try when the site was not there
const MOST := 4 << 20                   # bytes of an answer, LINK_CHEEVO_DATA

static var path := "user://achievements.json"

var on := false                         # what the player chose
var user := ""                          # name for signing in
var shown := ""                         # the name as the player writes it
var points := 0
var list: Array = []                    # [id, title, text, points, state, progress]: the last known one. state: 0 open, 1 earned, 2 cannot work here
var game := {}                          # what the server said about the game: title, count, done, points, all, broken
var trouble := ""                       # why nothing works at the moment, "" = all is well
var busy := false                       # the player waits for the sign-in
var library := LIBRARY
var site := Site.UNKNOWN                # does it accept the game file? Asked when the page is opened, before anybody signs in
var _asking := false
var _token := ""
var _core: RefCounted                   # the game that is connected
var _open := 0                          # requests that must not get lost: earned achievements on their way
var _notes: Array[String] = []
var _note_free := 0.0
var _again := 0.0                       # time until the game signs in once more, 0 = no need


func _ready() -> void:
	process_mode = Node.PROCESS_MODE_ALWAYS
	read_file()


# --- What is kept -------------------------------------------------------------------------------

func read_file() -> void:
	if not FileAccess.file_exists(path):
		return
	var json := JSON.new()
	var d = json.data if json.parse(FileAccess.get_file_as_string(path)) == OK else null
	if not d is Dictionary:
		return
	user = str(d.get("user", ""))
	shown = str(d.get("shown", user))
	_token = str(d.get("token", ""))
	points = int(d.get("points", 0)) if d.get("points") is float else 0
	on = d.get("on") == true and signed_in()
	list = d.get("list") if d.get("list") is Array else []
	list = list.filter(func(a) -> bool: return a is Array and a.size() == 6 and a[1] is String and a[2] is String and a[5] is String)
	game = d.get("game") if d.get("game") is Dictionary else {}


func write_file() -> void:
	DirAccess.make_dir_recursive_absolute(path.get_base_dir())
	var f := FileAccess.open(path + ".new", FileAccess.WRITE)
	if f == null:
		return
	f.store_string(JSON.stringify({"on": on, "user": user, "shown": shown, "token": _token, "points": points, "list": list, "game": game}))
	f.close()
	DirAccess.rename_absolute(path + ".new", path)


func signed_in() -> bool:
	return user != "" and _token != ""


# --- What the player does -----------------------------------------------------------------------

static func is_open() -> bool:
	return OPEN or host() != HOST or TRY in OS.get_cmdline_user_args()


## No name and no password is needed for this question.
func ask_site() -> void:
	if not is_open():
		site = Site.REFUSES
		trouble = "cheevo.refused"
		return
	if site != Site.UNKNOWN or _asking: return
	_asking = true
	_send(host() + "/dorequest.php", "r=gameid&m=" + EUROPE, "", func(status: int, body: PackedByteArray) -> void:
		_asking = false
		var json := JSON.new()
		var d: Dictionary = json.data if status == 200 and json.parse(body.get_string_from_utf8()) == OK and json.data is Dictionary else {}
		if d.get("Success") != true or not d.get("GameID") is float: return      # no answer: the page stays as it is
		site = Site.ACCEPTS if d.GameID > 0 and d.GameID < REFUSED_FROM else Site.REFUSES
		if (site == Site.REFUSES) == (trouble == "cheevo.refused"): return       # nothing new to show, and somebody may be typing
		trouble = "cheevo.refused" if site == Site.REFUSES else ""
		changed.emit())


## The password goes out once, and the server answers with a token.
func sign_in(name: String, password: String) -> void:
	if busy or name == "" or password == "" or not is_open():
		return
	busy = true
	trouble = ""
	changed.emit()
	_send(host() + "/dorequest.php", "r=login2&u=%s&p=%s" % [name.uri_encode(), password.uri_encode()], "application/x-www-form-urlencoded",
		func(status: int, body: PackedByteArray) -> void: _signed(status, body))


func _signed(status: int, body: PackedByteArray) -> void:
	busy = false
	var json := JSON.new()
	var d: Dictionary = json.data if json.parse(body.get_string_from_utf8()) == OK and json.data is Dictionary else {}
	if d.get("Success") == true and str(d.get("Token", "")) != "":
		user = str(d.get("User", ""))
		shown = str(d.get("DisplayName", user)) if str(d.get("DisplayName", "")) != "" else user
		_token = str(d.Token)
		points = int(d.get("SoftcoreScore", 0))
		on = true
		write_file()
	else:
		trouble = "cheevo.wrong" if status in [401, 403] or status == 200 else "cheevo.offline"
	changed.emit()


func sign_out() -> void:
	_disconnect_game()
	user = ""
	shown = ""
	_token = ""
	points = 0
	on = false
	list = []
	game = {}
	trouble = ""
	if FileAccess.file_exists(path):
		DirAccess.remove_absolute(path)
	changed.emit()


func set_on(yes: bool) -> void:
	on = yes and signed_in()
	if not on:
		_disconnect_game()
	write_file()
	changed.emit()


# --- The running game ---------------------------------------------------------------------------

## A game for one in the original mode was just started and has not made a step yet. Memory is followed from its start on, so a
## game that runs already cannot be connected.
func begin(core: RefCounted) -> void:
	_core = null
	if not on or core == null or not core.has_method(&"achieve"):
		return
	if not is_open():
		trouble = "cheevo.refused"
		return
	trouble = ""
	if core.achieve(Tell.ON, 0, 0, ("" if host() == HOST else host()).to_utf8_buffer()) != 0:
		return
	_core = core
	_login()


func _login() -> void:
	_again = 0.0
	_core.achieve(Tell.LOGIN_TOKEN, 0, 0, (user + "\n" + _token).to_utf8_buffer())


func end() -> void:
	_core = null


func connected() -> bool:
	return _core != null


## The game goes on, nothing is earned in it any more.
func leave_game() -> void: _disconnect_game()


func _disconnect_game() -> void:
	if _core:
		_core.achieve(Tell.OFF, 0, 0, PackedByteArray())
	_core = null


func ask_list() -> void:
	if _core:
		_core.achieve(Tell.LIST, 0, 0, PackedByteArray())


func _process(delta: float) -> void:
	_note_free -= delta
	if _note_free <= 0.0 and not _notes.is_empty():
		note.emit(_notes.pop_front())
		_note_free = 5.2
	if _core and _again > 0.0:
		_again -= delta
		if _again <= 0.0:
			_login()
	for n in 32:
		if _core == null:
			return
		var text: String = _core.achieve_message()
		if text == "":
			return
		var json := JSON.new()
		if json.parse(text) == OK and json.data is Dictionary:
			_take(json.data)


func _take(d: Dictionary) -> void:
	match d.get("do", ""):
		"hello": library = d.agent
		"request": _request(d)
		"user":
			points = int(d.points)
			shown = d.show if d.show != "" else d.name
			_token = d.token
			write_file()
			changed.emit()
		"refused":
			if not d.wrong:
				_unreachable()
				return
			trouble = "cheevo.again"        # the token is not good any more, for example after a new password
			_token = ""
			on = false
			write_file()
			_disconnect_game()
			_say(UiText.t(trouble))
			changed.emit()
		"game":
			trouble = ""
			game = d
			ask_list()
			_say(UiText.t("cheevo.ready") % [int(d.done), int(d.count)] if int(d.count) > 0 else UiText.t("cheevo.none"))
			changed.emit()
		"translated":                                         # for reports: what the set needs and this game does not know yet
			print("achievements: %d conditions, %d left out, missing: %s" % [int(d.count), int(d.out), d.missing])
		"no_game":
			if d.text == "offline":
				_unreachable()
				return
			trouble = {"version": "cheevo.version", "refused": "cheevo.refused"}.get(d.text, "cheevo.unknown")
			if d.text == "refused":
				site = Site.REFUSES
				game = {}
				list = []
			_say(UiText.t(trouble))
			changed.emit()
		"unlocked":
			_say(UiText.t("cheevo.got") % [d.title, int(d.points)])
			points += int(d.points)
			ask_list()
		"late": _say(UiText.t("cheevo.next"))
		"finished": _say(UiText.t("cheevo.all"))
		"offline": _say(UiText.t("cheevo.waits"))
		"online": _say(UiText.t("cheevo.sent"))
		"error": push_warning("achievements: the server refused something")
		"list":
			list = d.items
			write_file()
			changed.emit()


## No answer from the site. It is asked again while the game goes on, and what is played until then does not count.
func _unreachable() -> void:
	if trouble != "cheevo.offline":         # says so once
		_say(UiText.t("cheevo.offline"))
	trouble = "cheevo.offline"
	_again = AGAIN
	changed.emit()


func _say(text: String) -> void:
	_notes.append(text)


# --- Requests -----------------------------------------------------------------------------------

## Only for tests: a server on this PC. Nothing else is ever accepted.
static func host() -> String:
	var other := OS.get_environment("VD_RA_HOST")
	return other if other.begins_with("http://127.0.0.1:") else HOST


## Who asks, as retroachievements.org wants it: name/version (system) extensions.
func agent() -> String:
	var version := str(ProjectSettings.get_setting("application/config/version", "")).get_slice(" ", 0)
	if version == "":
		version = "0.0.0"
	return "VanillaDeluxe/%s (%s) %s" % [version, OS.get_name() + " " + ".".join(OS.get_version().split(".").slice(0, 2)), library]


func _request(d: Dictionary) -> void:
	var id := int(d.id)
	var core := _core
	var precious: bool = (d.post as String).begins_with("r=awardachievement")
	if precious:
		_open += 1
	_send(d.url, d.post, d.type, func(status: int, body: PackedByteArray) -> void:
		if precious:
			_open -= 1
		if _core == core and core != null:       # else it was for a game that is over
			core.achieve(Tell.ANSWER, id, status, body))


## done(status, body): status 0 = no connection.
func _send(url: String, post: String, type: String, done: Callable) -> void:
	if not url.begins_with(host() + "/"):
		done.call(0, PackedByteArray())
		return
	var h := HTTPRequest.new()
	h.timeout = WAIT
	h.body_size_limit = MOST
	h.max_redirects = 0
	h.use_threads = true
	add_child(h)
	h.request_completed.connect(func(result: int, status: int, _headers: PackedStringArray, body: PackedByteArray) -> void:
		h.queue_free()
		done.call(status if result == HTTPRequest.RESULT_SUCCESS else 0, body), CONNECT_ONE_SHOT)
	var head := PackedStringArray(["User-Agent: " + agent(), "Content-Type: " + (type if type != "" else "application/x-www-form-urlencoded")])
	if h.request(url, head, HTTPClient.METHOD_POST if post != "" else HTTPClient.METHOD_GET, post) != OK:
		h.queue_free()
		done.call.call_deferred(0, PackedByteArray())


## When the program ends: an achievement that was earned just now still gets a moment to arrive.
func finish(seconds: float) -> void:
	var until := Time.get_ticks_msec() + int(seconds * 1000.0)
	while _open > 0 and Time.get_ticks_msec() < until:
		await get_tree().process_frame
