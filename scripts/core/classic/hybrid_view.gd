class_name HybridView
extends SubViewport
## Composite the DS renderer and an isolated transparent world containing only things for
## which an imported replacement actually exists. The running core and its files are read-only.
const Actor = preload("../hd/wii/actors.gd")
const Tiles = preload("../hd/wii/tiles.gd")
const Library = preload("../hd/wii/library.gd")
const Character = preload("../hd/wii/character.gd")
const C := HdSprites.Col
const F := HdSprites.Flag
const COIN_TILES := [34, 35, 41, 45, 104, 105, 106]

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
var bounce_count := 0
var coin_count := 0
var pop_count := 0
var coin_mask := PackedInt32Array()
var coins := {}  # separate pool per genuine imported model
var coin_counts := {}
var prop_count := 0
var props := {}
var _prop_counts := {}
var _active_cells := {}
var _gone_cells := {}
var _last_area := ""
var _last_step := -1
var hidden_batches := 0
var hidden_sprites := 0
var _tiles_task := -1
var _tile_source := ""
var _images := {}
var _data_ok := false
var _auto_target := Vector2i.ZERO
var _auto_percent := 100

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
	for key in ["x:coin", "x:coin_blue", "x:coin_red"]: actors.library.prepare(key)
	for key in Library.Table.HYBRID_PROPS: actors.library.prepare("h:"+key)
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
	coin_mask.clear()
	_active_cells.clear(); _gone_cells.clear(); _last_area = ""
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


static func coin_tile(id: int) -> String:
	if id == HdFeed.BLUE_COIN: return "x:coin_blue"
	return "x:coin" if id in COIN_TILES else ""


static func is_coin_tile(id: int) -> bool:
	return coin_tile(id) != ""


static func coin_sprite(known: Array) -> String:
	if known.size() < 8 or known[0] != "coin": return ""
	var c: Color = known[4]
	# The reader's green/red tag is also used for mushrooms. The normal gold
	# coin is tagged green, so distinguish blue by its actual average colour.
	if c.b > c.r * 1.16 and c.b > c.g * 1.08: return "x:coin_blue"
	return "x:coin_red" if known[7] == "red" else "x:coin"


func _tile(key: String, place: Vector3, zoom := 1.0) -> void:
	if tiles.size() == stage_count:
		var s := Sprite3D.new()
		s.shaded = false
		s.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
		s.region_enabled = true
		s.pixel_size = 16.0 / 60.0
		s.texture_filter = BaseMaterial3D.TEXTURE_FILTER_LINEAR
		tiles_node.add_child(s); tiles.append(s)
	var one := tiles[stage_count]
	one.position = place
	one.scale = Vector3.ONE * zoom
	one.texture = tile_textures[key]
	var tick := int(feed.time * 60.0 + 0.5) / 4 % 16 if key != "used" else 0
	one.region_rect = Rect2(2, 2 + 64*tick, 60, 60)
	one.visible = true
	stage_count += 1


func _coin(place: Vector3, key: String) -> bool:
	# Use the genuine shared Wii U model, never a DS model or a tinted gold substitute.
	if key == "": return false
	var pool: Array = coins.get_or_add(key, [])
	var count: int = coin_counts.get(key, 0)
	if pool.size() == count:
		var c: Character = actors.library.character(key)
		if c == null: return false
		if c.model.data.source != "wiiu":
			c.free(); return false
		tiles_node.add_child(c); pool.append(c)
	var c: Character = pool[count]
	var scale_to := 15.0 / maxf(Library._tall(c.model.data), 1.0)
	var yaw := fposmod(feed.time * 60.0 * TAU / 64.0, TAU)
	c.transform = Transform3D(Basis(Vector3.UP, yaw).scaled(Vector3.ONE * scale_to), place + Vector3(0, -7.5, 0))
	c.visible = true
	coin_counts[key] = count + 1
	coin_count += 1
	return true


## These visual actor sprites have actual matching Wii U models in the player's
## files. Do not classify a hidden switch's full brick as the switch itself.
static func prop_sprite(kind: int, box: Rect2i, full: float) -> String:
	if kind == 0x79 and box.size.x >= 20 and box.size.y >= 12: return "h:W_yougan"
	if kind in [0xf3,0xf5,0xf7] and full >= 1.0 and box.size == Vector2i(16,16): return ""
	if kind not in [0xf2,0xf3,0xf4,0xf5,0xf6,0xf7] or box.size.x < 12 or box.size.x > 24 or box.size.y < 3 or box.size.y > 18: return ""
	return "h:switch_question" if kind in [0xf2,0xf3] else "h:switch_p" if kind in [0xf4,0xf5] else "h:switch_mark"


func _prop(key: String, place: Vector3, extent: Vector2, turn: Basis) -> bool:
	var pool: Array = props.get_or_add(key,[])
	var count: int = _prop_counts.get(key,0)
	if pool.size() == count:
		var c: Character = actors.library.character(key)
		if c == null: return false
		if c.model.data.source != "wiiu": c.free(); return false
		var lo := Vector3(INF,INF,INF); var hi := -lo
		for surface in c.model.data.surfaces:
			for p: Vector3 in surface.pos:
				lo = lo.min(p); hi = hi.max(p)
		if hi.x <= lo.x or hi.y <= lo.y:
			c.free(); return false
		tiles_node.add_child(c); pool.append([c,lo,hi])
	var row: Array = pool[count]
	var c: Character = row[0]
	var lo: Vector3 = row[1]; var hi: Vector3 = row[2]
	var scale_to := Vector3(extent.x / (hi.x-lo.x), extent.y / (hi.y-lo.y), extent.x / (hi.x-lo.x))
	c.transform = Transform3D(turn * Basis.from_scale(scale_to),place - turn*((lo+hi)*scale_to*0.5))
	c.visible = true
	_prop_counts[key] = count + 1
	prop_count += 1
	return true


# Match the exact individual Classic quad to the raw native row. Classic may combine
# touching sprites; never hide a grouped or unrelated sprite, or one belonging to the HUD.
static func sprite_group(block: PackedByteArray, s: PackedInt32Array, o: int) -> int:
	if s[o+C.FLAGS] & (F.SCREEN | F.WINDOW): return -1
	var owner := s[o+C.OBJECT] & 0xffffffff
	var wanted := -1
	for i in block.decode_u32(36):
		var b := block.decode_u32(40) + i*96
		var flags := block.decode_u32(b+40)
		if flags & 9 or bool(flags & 2) != bool(s[o+C.FLAGS] & F.AFFINE) or bool(flags & 4) != bool(s[o+C.FLAGS] & F.BLEND): continue
		if block.decode_u32(b+84) != owner or block.decode_s32(b+44) != s[o+C.PRIORITY]: continue
		if block.decode_s32(b+16) != s[o+C.X] or block.decode_s32(b+20) != s[o+C.Y]: continue
		if block.decode_s32(b+32) != s[o+C.BOX_W] or block.decode_s32(b+36) != s[o+C.BOX_H]: continue
		if block.decode_s32(b+8) != s[o+C.W] or block.decode_s32(b+12) != s[o+C.H]: continue
		if wanted != -1: return -1
		wanted = b
	if wanted == -1: return wanted
	# Native non-affine sprites of exactly the same movement can have shared pixels.
	if not (s[o+C.FLAGS] & F.AFFINE):
		for q in range(0,s.size(),C.SIZE):
			if q == o or s[q+C.FLAGS] & (F.SCREEN | F.WINDOW | F.AFFINE): continue
			if s[q+C.PRIORITY] != s[o+C.PRIORITY] or bool(s[q+C.FLAGS] & F.BLEND) != bool(s[o+C.FLAGS] & F.BLEND): continue
			if s[q+C.X]-s[q+C.LAST_X] != s[o+C.X]-s[o+C.LAST_X] or s[q+C.Y]-s[q+C.LAST_Y] != s[o+C.Y]-s[o+C.LAST_Y]: continue
			var dx := s[q+C.X] - s[o+C.X]; var dy := s[q+C.Y] - s[o+C.Y]
			if dx < s[o+C.W]*4096 and dx > -s[q+C.W]*4096 and dy < s[o+C.H]*4096 and dy > -s[q+C.H]*4096: return -1
	return wanted


func _objects(block: PackedByteArray, s: PackedInt32Array, cells: Dictionary) -> Dictionary:
	var skip := {}
	var keys: PackedInt64Array = feed.lists.get("w_sprite_key", PackedInt64Array())
	for i in mini(keys.size(), s.size()/C.SIZE):
		var o := i*C.SIZE
		if s[o+C.FLAGS] & (F.SCREEN | F.WINDOW) or s[o+C.PRIORITY] >= 2: continue
		var name: Array = actors._reader.what(keys[i])
		var coin_key := coin_sprite(name)
		var k := s[o+C.KIND]
		if coin_key == "" and (k not in [0xf0,0xf1,0xf2,0xf3,0xf4,0xf5,0xf6,0xf7,0x79] or not name.is_empty()): continue
		var q: Dictionary = actors.small._look.get(keys[i],{})
		if q.is_empty(): continue
		var box: Rect2i = q.box
		var center := Vector2(s[o+C.X],s[o+C.Y])/4096.0 + Vector2(s[o+C.BOX_W],s[o+C.BOX_H])*0.5
		var group := sprite_group(block,s,o)
		if group < 0: continue
		if coin_key != "":
			# Only the coin itself (never a bubble, score number or HUD sprite).
			if not _coin(Vector3(center.x,-center.y,0.0),coin_key): continue
			block.encode_float(group+80,0.0)
			pop_count += 1; hidden_sprites += 1
			continue
		var key := prop_sprite(k,box,q.full) if name.is_empty() else ""
		if key != "":
			# Do not replace a sprite with an unrelated 3D batch if the same actor
			# already has an imported model, and do not lose native mask ownership.
			var same_model := false
			var own := s[o+C.OBJECT]
			var batches: PackedInt32Array = feed.lists.get("d3_batch",PackedInt32Array())
			if own != 0:
				for b in range(0,batches.size(),HdFeed.Batch.SIZE):
					if batches[b+HdFeed.Batch.OBJECT] == own and batches[b+HdFeed.Batch.KIND] == 4: same_model = true; break
			if same_model: continue
			var ext := Vector2(box.size)
			var shift := Vector2(box.position)+ext*0.5-Vector2(s[o+C.W],s[o+C.H])*0.5
			var turn := Basis.IDENTITY
			if s[o+C.FLAGS] & F.AFFINE:
				# The switch must keep the exact size the DS presents as it is pressed.
				# Rotation or shear with an unknown pivot retains the actual DS sprite.
				if s[o+C.PB] != 0 or s[o+C.PC] != 0 or s[o+C.PA] <= 0 or s[o+C.PD] <= 0: continue
				var grow := Vector2(256.0 / s[o+C.PA],256.0 / s[o+C.PD])
				ext *= grow; shift *= grow
			else:
				if s[o+C.FLAGS] & F.HFLIP: shift.x *= -1; turn = Basis(Vector3.UP,PI)*turn
				if s[o+C.FLAGS] & F.VFLIP: shift.y *= -1; turn = Basis(Vector3.BACK,PI)*turn
			var at := center + shift
			if _prop(key,Vector3(at.x,-at.y,0.0),ext,turn):
				block.encode_float(group+80,0.0)
				hidden_sprites += 1
			continue
		if k not in [0xf0,0xf1,0xf3,0xf5,0xf7]: continue
		if box.size.x < 14 or box.size.y < 14 or (k >= 0xf3 and (q.full < 1.0 or box.size != Vector2i(16,16))): continue
		var chosen := ""
		var near := 20.0
		var from := Vector2i.ZERO
		for cell: Vector2i in _gone_cells:
			var record: Array = _gone_cells[cell]
			var d := (Vector2(cell)*16+Vector2(8,8)).distance_to(center) + float(feed.step - record[1])*0.05
			if d < near: near = d; chosen = record[0]; from = cell
		# In a first frame, or after a camera cut, classify only an actual full block.
		if chosen == "":
			chosen = "block_anime" if k >= 0xf3 else "hatena_anime" if q.white > 12 else "used" if q.most > 0.4 else "block_anime"
		if not tile_textures.has(chosen): continue
		# The visible part of the OAM picture is its real animated position.
		center += Vector2(box.position) + Vector2(box.size)*0.5 - Vector2(s[o+C.W],s[o+C.H])*0.5
		var zoom := 1.0
		if s[o+C.FLAGS] & F.AFFINE:
			var det := float(s[o+C.PA])*s[o+C.PD] - float(s[o+C.PB])*s[o+C.PC]
			zoom = 256.0 / maxf(1.0,sqrt(absf(det)))
		_tile(chosen,Vector3(center.x,-center.y,0.0),zoom)
		block.encode_float(group+80,0.0)
		hidden_sprites += 1; bounce_count += 1
		if near < 20.0 and cells.has(from): skip[from] = true
	return skip


# The DS level layer is a wrapped hardware tilemap. Mark only coin cells whose
# real replacement is already loaded; the Hybrid compositor makes those cells
# transparent to the lower scenery. No actual native tile or shared texture is edited.
func _blocks_and_coins(block: PackedByteArray, s: PackedInt32Array) -> void:
	stage_count = 0; bounce_count = 0; coin_count = 0; pop_count = 0; prop_count = 0
	_prop_counts.clear()
	coin_mask.clear()
	coin_counts.clear()
	var seen: PackedInt32Array = feed.lists.get("level_tiles",PackedInt32Array())
	var cells := {}
	var mask_layer := -1
	var offset := Vector2i.ZERO
	if feed.area_name != _last_area or feed.step < _last_step:
		_active_cells.clear(); _gone_cells.clear()
	_last_area = feed.area_name; _last_step = feed.step
	if seen.size() >= 4 and seen[2] > 0 and seen[3] > 0 and seen.size() >= 4+seen[2]*seen[3]:
		var total := seen[2]*seen[3]
		var flags := seen[4+total] if 4+total < seen.size() else 0
		for j in total:
			var cell := Vector2i(seen[0]+j%seen[2],seen[1]+j/seen[2])
			var id := HdFeed._switched(seen[4+j],flags)
			var key := block_face(id)
			if key != "": cells[cell] = key
			if _active_cells.has(cell) and key != _active_cells[cell]:
				_gone_cells[cell] = [_active_cells[cell],feed.step]
		# Offset from a hardware picture coordinate to a level pixel. The ordinary
		# scrolling layer and game camera differ by whole cells, including wrap.
		for n in 4:
			var o := block.decode_u32(32)+n*128
			if block.decode_s32(o+24) != 0 and block.decode_s32(o+16) != 0 and block.decode_s32(o+12) == 0:
				offset = Vector2i(floori(feed.camera.x)-floori(block.decode_s32(o+64)/4096.0),floori(feed.camera.y)-floori(block.decode_s32(o+68)/4096.0))
				if offset.x%16 == 0 and offset.y%16 == 0: mask_layer = n
				break
		if mask_layer >= 0:
			coin_mask = PackedInt32Array([seen[0],seen[1],seen[2],seen[3],offset.x,offset.y,mask_layer])
			coin_mask.resize(7+total)
			for j in total:
				var key := coin_tile(HdFeed._switched(seen[4+j],flags))
				if key == "": continue
				var place := Vector3((seen[0]+j%seen[2])*16.0+8,-(seen[1]+j/seen[2])*16.0-8,0)
				if _coin(place,key): coin_mask[7+j] = 1
	for cell in _gone_cells.keys():
		if feed.step - _gone_cells[cell][1] > 90: _gone_cells.erase(cell)
	if coin_count == 0: coin_mask.clear()
	var skip := _objects(block,s,cells)
	for cell: Vector2i in cells:
		if skip.has(cell) or not tile_textures.has(cells[cell]): continue
		_tile(cells[cell],Vector3(cell.x*16.0+8,-cell.y*16.0-8,0))
	_active_cells = cells
	for i in range(stage_count,tiles.size()): tiles[i].visible = false
	for key in coins:
		for i in range(coin_counts.get(key,0),coins[key].size()): coins[key][i].visible = false
	for key in props:
		for i in range(_prop_counts.get(key,0),props[key].size()): props[key][i][0].visible = false


# Only the transparent actor layer changes resolution. Keep the original DS image, masking,
# composition, camera framing and HUD at their existing sizes.
func _size_layers(target: Vector2i) -> void:
	var percent: int = UiSettings.SHARES[UiSettings.num("hybrid_render")]
	if percent == 0:
		if target != _auto_target:
			_auto_target = target
			_auto_percent = 100
			if DisplayServer.get_name() != "headless":
				var fit := GfxFit.values_for(GfxStart.card(), RenderingServer.get_current_rendering_method(), OS.get_memory_info().get("physical", 0), target)
				_auto_percent = fit.get("deluxe_share", GfxFit.LEAST if fit.get("graphics", -1) == CoreOptions.Graphics.CLASSIC else 100)
		percent = _auto_percent
	var model_size := Vector2i(Vector2(target) * CoreOptions.share_of(percent, Vector2(target))).max(Vector2i(2, 2))
	if models.size != model_size: models.size = model_size
	if size != target: size = target
	if display.size != Vector2(target): display.size = Vector2(target)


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
	_size_layers(target)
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
	_blocks_and_coins(block,original_s)
	camera.follow(feed,1.0,Vector2(target))
	stage.line_up(camera.position)
	render_target_update_mode = SubViewport.UPDATE_ALWAYS
	models.render_target_update_mode = SubViewport.UPDATE_ALWAYS
	return block
