extends Node
# Run with the repository project and an isolated user profile:
# WIIU_DIR=<locally imported assets> godot --headless res://tools/package/tests/hybrid_pickups.tscn
# Drives the actual Hybrid actor pipeline with controlled native sprite rows.
const Actors = preload("res://scripts/core/hd/wii/actors.gd")
var bad := 0
var n := 0
func check(ok: bool, label: String) -> void:
	n += 1
	if not ok:
		printerr("FAIL ", label)
		bad += 1

func _ready() -> void: call_deferred("_run")
func _run() -> void:
	var a := Actors.new()
	add_child(a)
	a.set_process(false)
	a.imported_only = true
	a.library.sources.assign(["wiiu"])
	var f := HdFeed.new()
	const OWNER := 12024
	for spec: Array in [[0, "red", "x:mushroom"], [2, "red", "x:flower"], [0, "green", "x:mushroom_1up"], [20, "green", "x:mushroom_mini"], [1, "red", "x:star"]]:
		var key: String = spec[2]
		a.library.prepare(key)
		var limit := Time.get_ticks_msec() + 30000
		while not a.library.is_ready(key) and Time.get_ticks_msec() < limit:
			await get_tree().process_frame
		var model := a.library.character(key)
		print("Test ",key," wiiu=",a.library.source_of(key))
		check(model != null, key+" supplied model")
		if not model: continue
		model.free()
		var cache_key: int = 100 + spec[0]
		a._reader._known[cache_key] = ["item",spec[0],0,0,Color.WHITE,16,16,spec[1]]
		var instance := 0
		for tick in 26:
			var s := PackedInt32Array()
			s.resize(24)
			s[1] = OWNER; s[2] = HdFeed.ITEM; s[13] = 2 if tick < 20 else 1
			s[5]=360*4096; s[6]=(420-tick)*4096; s[7]=s[5]; s[8]=s[6]+4096
			s[9]=16; s[10]=16; s[11]=16; s[12]=16
			f.lists = {"w_sprite":s, "w_sprite_key":PackedInt64Array([cache_key]), "state":PackedInt32Array([tick])}
			f.inside = {OWNER:HdFeed.BEHIND_BLOCK} if tick < 8 else {}
			a.step(f)
			a.show_moment(f,1.0)
			var r: Dictionary = a._flat.get(OWNER*4096,{})
			check(a.hidden_sprites.has(0) and f.lists.w_sprite[4]&128 != 0, key+" hides DS "+str(tick))
			check(r.get("figure","") == key and r.get("character") != null, key+" uses correct model "+str(tick))
			if not r.get("character"): continue
			check(r.character.model.data.source=="wiiu",key+" genuine model")
			check((r.character.position.z<0) == (tick<20),key+" native depth "+str(tick))
			if tick==0: instance=r.character.get_instance_id()
			check(instance==r.character.get_instance_id(),key+" no swap mid emergence")
		f.lists = {}; f.inside = {}; a.step(f)
	for variant: Array in [[0x20,["item",0],null], [HdFeed.ITEM,["item",3],null], [HdFeed.ITEM,["goomba",0],null], [HdFeed.ITEM,["item",2],HdFeed.INTO]]:
		check(not Actors.hybrid_pickup_behind(variant[0],variant[1],variant[2]),"preserves unrelated, unmapped or foreground-occluded actor")
	a.small.scenery.free(); a.small.free(); a.players.free(); a.frozen.free()
	a.free()
	print("HYBRID_PICKUPS ",n-bad," passed, ",bad," failed")
	get_tree().quit(2 if bad else 0)
