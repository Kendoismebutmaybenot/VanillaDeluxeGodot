class_name NetProviderVisit
extends NetProvider
## Joins a game that is running already: any open one (quick play), or that of a friend by its code. Not a service: the core finds the
## games in the public address book and the PCs talk to each other (docs/QUICKPLAY.md). From then on OpenPlay looks after it.

var code_wanted := ""
var log_file := NetLog.new()


func id() -> String: return "visit"
func title() -> String: return UiText.t("menu.quick")
func why_not() -> String: return "" if link and link.ready() else NetLink.NO_GAME
func now() -> Dictionary: return link.status().get("visit", {}) if link else {}


## code_of: "" = any game that is open. rival: comes to fight, only where that is allowed.
func seek(code_of := "", rival := false) -> void:
	leave()
	error = ""
	if why_not() != "": return _fail(why_not())
	code_wanted = code_of
	settings = {"mode": "coop"}
	OpenPlay.prepare(link, player_name)
	if link.core == null: return _fail(link.error())
	if link.command("visit code %s 1" % code_of if code_of != "" else "visit seek %d" % int(rival)): state = State.WORKING
	else: _fail(UiText.t("quick.blocked") if now().get("error", "") == "network" or link.error() == "" else link.error())


func leave() -> void:
	if state != State.OFF and link and link.core: link.command("visit leave")
	state = State.OFF


func poll() -> void:
	if state != State.WORKING: return
	log_file.take(link.status())
	if now().get("role", "") != "guest": return
	state = State.PLAYING
	started.emit()


func playing() -> void: log_file.take(link.status())
func is_host() -> bool: return false
func own_first() -> int: return maxi(0, int(now().get("seat", 0)))
func own_seats() -> int: return maxi(1, int(now().get("count", 1)))
