class_name HybridView
extends SubViewport
## Composite the DS renderer and an isolated transparent world containing only things for
## which an imported replacement actually exists. The running core and its files are read-only.
const Actor = preload("../hd/wii/actors.gd")
const Tiles = preload("../hd/wii/tiles.gd")
const Library = preload("../hd/wii/library.gd")

class Frame extends RefCounted:
	var lists: Dictionary
	var core: RefCounted
	func get_lists() -> Dictionary: return lists
	func get_state() -> Dictionary: return core.get_state()

var models := SubViewport.new()
var camera := HdCamera.new()
var stage := HdStage.new()
var actors := Actor.new()
var light := HdLight.new()
var feed := HdFeed.new()
var frame := Frame.new()
var display := TextureRect.new()
var tile_textures := {}
var tiles: Array[Sprite3D] = []
var tiles_node := Node3D.new()
var stage_count := 0
var hidden_batches := 0
var hidden_sprites := 0
var _tiles_task := -1
var _tile_source := ""
var _images := {}
var _data_ok := false

func open(rom: PackedByteArray) -> void:
	disable_3d = true
	render_target_update_mode = SubViewport.UPDATE_DISABLED
	models.own_world_3d = true
	models.transparent_bg = true
	models.msaa_3d = Viewport.MSAA_2X
	models.render_target_update_mode = SubViewport.UPDATE_DISABLED
	add_child(models)
	models.add_child(camera); models.add_child(light); models.add_child(stage); models.add_child(tiles_node)
	light.show_finish(false)
	light.environment.background_color = Color.TRANSPARENT
	light.environment.glow_enabled = false
	light.environment.volumetric_fog_enabled = false
	stage.add_child(actors)
	actors.imported_only = true
	actors.library.sources.assign(["wiiu"])
	actors.library.round_shapes = false
	actors.players.imported_only = true
	actors.open(rom)
	# HdScene normally owns this extra scenery node. Hybrid never draws it, but must still free it.
	actors.small.scenery.visible = false
	actors.small.add_child(actors.small.scenery)
	_data_ok = actors.library.available("wiiu")
	if _data_ok:
		_tile_source = Library.folder_of("wiiu", actors.library._roots.wiiu)
		_tiles_task = WorkerThreadPool.add_task(_read_tiles)
	camera.make_current()
	display.expand_mode = TextureRect.EXPAND_IGNORE_SIZE
	display.mouse_filter = Control.MOUSE_FILTER_IGNORE
	var mat := ShaderMaterial.new()
	mat.shader = preload("shaders/hybrid_mix.gdshader")
	mat.set_shader_parameter("models", models.get_texture())
	display.material = mat
	add_child(display)

func _read_tiles() -> void:
	var source = Tiles.open(_tile_source)
	if not source: return
	for name: String in ["hatena_anime","block_anime","used"]:
		var img: Image = source.image(name) if name == "used" else source.sheet(name)
		if img and img.get_width() == 64 and img.get_height() == (64 if name == "used" else 1024):
			_images[name] = img

func _tiles_ready() -> void:
	if _tiles_task < 0 or not WorkerThreadPool.is_task_completed(_tiles_task): return
	WorkerThreadPool.wait_for_task_completion(_tiles_task)
	_tiles_task = -1
	for key in _images: tile_textures[key] = ImageTexture.create_from_image(_images[key])
	_images.clear()

func _exit_tree() -> void:
	if _tiles_task >= 0: WorkerThreadPool.wait_for_task_completion(_tiles_task)
	frame.core = null
	frame.lists = {}

func stop() -> void:
	render_target_update_mode = SubViewport.UPDATE_DISABLED
	models.render_target_update_mode = SubViewport.UPDATE_DISABLED

func attach_base(base: Texture2D, under: Texture2D) -> void:
	display.texture = base
	display.material.set_shader_parameter("under", under)

# Only actual common interaction cells. Everything else, including decorative bricks
# and ground tiles, stays in the DS scene. Read the live tile window again after hits and switches.
static func block_face(id: int) -> String:
	if id == 24: return "used"
	if id >= 80 and id <= 95: return "block_anime"
	if id in [48, 49] or id >= 64 and id <= 79: return "hatena_anime"
	return ""


func _blocks() -> void:
	stage_count = 0
	var seen: PackedInt32Array = feed.lists.get("level_tiles", PackedInt32Array())
	if seen.size() >= 4 and seen[2] > 0 and seen[3] > 0 and seen.size() >= 4 + seen[2] * seen[3] and not tile_textures.is_empty():
		var m := 4 + seen[2] * seen[3]
		var flags := seen[m] if m < seen.size() else 0
		for ix in range(4, m):
			var id := HdFeed._switched(seen[ix],flags) if flags else seen[ix]
			var key := block_face(id)
			if not tile_textures.has(key): continue
			if tiles.size() == stage_count:
				var s := Sprite3D.new()
				s.shaded = false
				s.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
				s.region_enabled = true
				s.pixel_size = 16.0 / 60.0
				s.texture_filter = BaseMaterial3D.TEXTURE_FILTER_LINEAR
				tiles_node.add_child(s); tiles.append(s)
			var one := tiles[stage_count]
			var k := ix - 4
			one.position = Vector3(16.0 * (seen[0] + k % seen[2]) + 8.0, -16.0 * (seen[1] + k / seen[2]) - 8.0, 0.0)
			one.texture = tile_textures[key]
			var tick := int(feed.time * 60.0 + 0.5) / 4 % 16 if key != "used" else 0
			one.region_rect = Rect2(2, 2 + 64*tick, 60, 60)
			one.visible = true
			stage_count += 1
	for i in range(stage_count,tiles.size()): tiles[i].visible = false

func apply(core: RefCounted, lists: Dictionary, block: PackedByteArray, target: Vector2i) -> PackedByteArray:
	hidden_batches = 0; hidden_sprites = 0
	if not _data_ok or not ClassicView.has_counters(block) or block.decode_u32(192) != 0 or not lists.has("w_info"):
		stop(); return block
	frame.core = core
	frame.lists = lists.duplicate()
	# The existing actor rig marks entries in place. Copy only the two arrays it changes.
	for key in ["d3_batch", "w_sprite"]:
		if lists.has(key): frame.lists[key] = lists[key].duplicate()
	feed.update(frame)
	if not feed.has_level_lists or not feed.in_level():
		stop(); return block
	_tiles_ready()
	size = target; models.size = target; display.size = Vector2(target)
	actors.receive(feed.lists)
	block = block.duplicate()   # never edit the native feed, including on fallback
	var old: PackedInt32Array = lists.get("d3_batch", PackedInt32Array())
	var original_s: PackedInt32Array = lists.get("w_sprite", PackedInt32Array())
	actors.step(feed)
	actors.show_moment(feed,1.0)
	var after: PackedInt32Array = feed.lists.get("d3_batch", PackedInt32Array())
	var n := block.decode_u32(128)
	var c := block.decode_u32(132)
	# Classic and detailed batch lists are emitted from the same array. Check the
	# count, owner, index count and the change in kind before removing any DS batch.
	if old.size() == after.size() and old.size() == n * HdFeed.Batch.SIZE:
		for i in n:
			var d := i * HdFeed.Batch.SIZE
			var b := c + i * 64
			if old[d+6] != 4 and after[d+6] == 4 and block.decode_u32(b+56) == (old[d+12] & 0xffffffff) and block.decode_u32(b+4) == old[d+4]:
				block.encode_u32(b+4,0)
				hidden_batches += 1
	# The Classic path groups several sprites of a character into one quad.
	# Clear a group only when all of its members' images were actually replaced.
	var owners := {}
	var handled := {}
	for i in original_s.size()/24:
		var o := i*24
		if original_s[o+4] & 129: continue
		var own := original_s[o+1]
		if own == 0: continue
		owners[own] = 1 + int(owners.get(own,0))
		if actors.hidden_sprites.has(i): handled[own] = 1 + int(handled.get(own,0))
	for i in block.decode_u32(36):
		var b := block.decode_u32(40) + i*96
		var own := block.decode_u32(b+84)
		if own and owners.has(own) and owners[own] == handled.get(own,0) and not (block.decode_u32(b+40)&9):
			block.encode_float(b+80,0.0)
			hidden_sprites += 1
	for r: Dictionary in actors._flat.values():
		if not r.seen or not r.character: continue
		var owner: int = r.get("owner",0)
		r.character.visible = owner != 0 and owners.has(owner) and owners[owner] == handled.get(owner,0)
	_blocks()
	camera.follow(feed,1.0,Vector2(target))
	stage.line_up(camera.position)
	render_target_update_mode = SubViewport.UPDATE_ALWAYS
	models.render_target_update_mode = SubViewport.UPDATE_ALWAYS
	return block
