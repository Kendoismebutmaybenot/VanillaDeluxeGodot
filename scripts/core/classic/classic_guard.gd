class_name ClassicGuard
## A graphics driver that dies ends the program, and at the next start it would happen again. Intel Iris Xe does that a few seconds after
## ClassicDraw begins (four reports up to 1.0.6, the 3D styles run there). So that way of drawing is written down while it is in use.
## When the driver died in the session before (the log says so) and it was in use, this card goes on without it: the DS picture in
## 4:3 instead of the wide one. When it died twice in a row in a 3D style, the game starts in the Original style.
## Another card or another driver begins anew.

const FILE := "user://graphics_guard.json"
const LOG := "user://reports/log-before.txt"
const LOST := "device was lost"
const NOT_ON := ["Iris(R) Xe", "GeForce GT 730"]           # the second: five reports in a row on 28 Dec. Until a player has seen it work there: start the program with -- --try-wide
const TRY := "--try-wide"

static var file := FILE                  # for tests
static var log_file := LOG
static var test_card := ""
static var _d := {}                      # card, using, stopped, lost, told
static var _off := false
static var _news := ""


static func card() -> String:
	return test_card if test_card != "" else "%s, %s" % [RenderingServer.get_video_adapter_name(), RenderingServer.get_video_adapter_api_version()]


## Once, before anything is drawn. True: the driver died twice in a row in a 3D style.
static func at_start() -> bool:
	var v = JSON.parse_string(FileAccess.get_file_as_string(file)) if FileAccess.file_exists(file) else null
	_d = v if v is Dictionary and v.get("card", "") == card() else {"card": card()}
	_news = ""
	var died := FileAccess.file_exists(log_file) and LOST in FileAccess.get_file_as_string(log_file)
	var before := _d.duplicate()
	if died and _d.get("using", false):
		_d["stopped"] = true
		_news = "guard.wide"
	_d["lost"] = int(_d.get("lost", 0)) + 1 if died and not _d.get("using", false) else 0
	_d["using"] = false
	var twice: bool = _d.lost >= 2
	if twice:
		_d["lost"] = 0
		_news = "guard.style"
	_off = _d.get("stopped", false) or NOT_ON.any(func(n: String) -> bool: return n in card())
	if TRY in OS.get_cmdline_user_args(): _off = false
	if _d != before and (died or FileAccess.file_exists(file)): _keep()
	return twice


static func _keep() -> void:
	var f := FileAccess.open(file, FileAccess.WRITE)
	if f: f.store_string(JSON.stringify(_d)); f.close()


## Whether ClassicDraw may be used on this PC.
static func allowed() -> bool: return not _off


## It draws from now on.
static func begins() -> void:
	if _d.get("using", false): return
	_d["using"] = true
	_keep()


## It does not any more, or the program closes normally.
static func ends() -> void:
	if not _d.get("using", false): return
	_d["using"] = false
	_keep()


## What the menu has to say, once: a key of UiText, "" = nothing.
static func news() -> String:
	var key := _news
	_news = ""
	return key


## The first time that a style would be wide and is not: a key of UiText, once for each card.
static func why_narrow() -> String:
	if not _off or _d.get("told", false): return ""
	_d["told"] = true
	_keep()
	return "guard.narrow"
