class_name LookGuard
## A look of the Deluxe scenery that closes the program on this PC (a graphics driver that cannot translate one of its shaders) must not
## do so again at every start. Its name is written to a file before its shaders are made and taken away once it was drawn. When the
## file is still there at the next start, the program ended in between: the look goes back to Clean, and the main menu says so once.

const FILE := "user://look_trying.txt"
const SAFE := "clean"
const ENOUGH := 90            # drawn pictures until a look counts as good

static var file := FILE       # for tests
static var stopped := ""      # the look that was on its way when the program ended
static var _trying := ""
static var _good := {}
static var _drawn := 0


## Before anything of the scenery is made.
static func at_start() -> void:
	if not FileAccess.file_exists(file): return
	var look := FileAccess.get_file_as_string(file).strip_edges()
	DirAccess.remove_absolute(file)
	if look == "" or look != CoreOptions.deluxe_style(): return
	stopped = look
	CoreOptions.set_deluxe_style(SAFE)


## The shaders of this look are about to be made.
static func trying(look: String) -> void:
	if look == _trying or look == "": return
	_trying = look
	_drawn = 0
	if look == SAFE or _good.has(look):
		at_end()
		return
	var f := FileAccess.open(file, FileAccess.WRITE)
	if f: f.store_string(look); f.close()


## One picture with this look was drawn.
static func drawn(look: String) -> void:
	if look != _trying or _good.has(look): return
	_drawn += 1
	if _drawn >= ENOUGH: fine(look)


static func fine(look: String) -> void:
	if _good.has(look): return
	_good[look] = true
	if look == _trying: at_end()


## Also when the program closes normally.
static func at_end() -> void:
	if FileAccess.file_exists(file): DirAccess.remove_absolute(file)


## What the main menu says, once. "" = nothing.
static func news() -> String:
	var look := stopped
	stopped = ""
	return look
