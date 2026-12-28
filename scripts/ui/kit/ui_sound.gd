class_name UiSound
## Menu sounds out of the ROM's own sound archive. Silent without a ROM and in headless runs. Each one is worked out completely once, at the
## start and beside the pictures: nothing that happens on a page can cut it off.

const NAMES := {"cursor": "SE_SYS_CURSOR", "decide": "SE_SYS_DECIDE", "back": "SE_SYS_BACK", "open": "SE_SYS_WINDOW_OPEN",
	"close": "SE_SYS_WINDOW_CLOSE", "pause": "SE_SYS_PAUSE", "no": "SE_SYS_WARNING", "world": "SE_SYS_WORLD_CHG"}

static var player: Node        # one AudioStreamPlayer for each name
static var last := ""          # for tests
static var count := 0
static var _task := -1


## Creates the players once, below `parent`. Never in a headless run, so tests make no sound.
static func start(parent: Node) -> void:
	if DisplayServer.get_name() == "headless" or not RomStore.is_ready():
		return
	if player == null or not is_instance_valid(player):
		player = Node.new()
		player.process_mode = Node.PROCESS_MODE_ALWAYS
		parent.add_child(player)
		for name: String in NAMES:
			var p := AudioStreamPlayer.new()
			p.name = name
			p.max_polyphony = 6
			player.add_child(p)
		wait()
		_task = WorkerThreadPool.add_task(_make, false, "menu sounds")


static func wait() -> void:
	if _task >= 0: WorkerThreadPool.wait_for_task_completion(_task)
	_task = -1


static func _make() -> void:
	for name: String in NAMES: _have.call_deferred(name, PortSound.recording(NAMES[name]))


static func _have(name: String, sound: AudioStreamWAV) -> void:
	if player and is_instance_valid(player) and sound: (player.get_node(name) as AudioStreamPlayer).stream = sound


static func play(name: String) -> void:
	last = name
	count += 1
	var loud := UiSettings.num("menuvol")
	if player and is_instance_valid(player) and NAMES.has(name) and loud > 0:
		var p: AudioStreamPlayer = player.get_node(name)
		p.volume_db = linear_to_db(loud / 10.0)
		if p.stream: p.play()
