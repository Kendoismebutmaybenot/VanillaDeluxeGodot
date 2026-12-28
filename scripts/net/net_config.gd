class_name NetConfig
extends RefCounted
## Reads scripts/net/online.cfg. A file user://online.cfg wins, for tests on one PC.

static var _file: ConfigFile


static func _get_value(section: String, key: String, fallback: Variant) -> Variant:
	if not _file:
		_file = ConfigFile.new()
		if _file.load("user://online.cfg") != OK:
			_file.load("res://scripts/net/online.cfg")
	return _file.get_value(section, key, fallback)


## For tests: values instead of the file
static func use(values: ConfigFile) -> void:
	_file = values


## Tests on one PC: address of made-up routers (core/net/tests/net_lab.cpp), only from user://online.cfg
static func lab() -> String:
	return str(_get_value("direct", "lab", "")).strip_edges()


## Open games: the name of the list they are in. "" = that of the players. Every test uses one of its own
static func space() -> String:
	return str(_get_value("open", "space", "")).strip_edges()


## Address of a made-up address book for tests, "" = the public one
static func book() -> String:
	return str(_get_value("open", "book", "")).strip_edges()


static func upnp() -> bool:
	return bool(_get_value("direct", "upnp", true))


static func stun() -> Array:
	var list: Variant = _get_value("direct", "stun", [])
	return list if list is Array else []


## Number of the application at Discord, "" = the status there is off
static func discord_id() -> String:
	return str(_get_value("discord", "app_id", "")).strip_edges()


static func yougame_id() -> String:
	return str(_get_value("yougame", "game_id", "")).strip_edges().to_lower()


static func yougame_mode() -> String:
	return str(_get_value("yougame", "mode", "coop")).strip_edges().to_lower()
