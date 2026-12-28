class_name HdShine
extends CompositorEffect
## HDR for the 3D styles. Their light was made for a screen that ends at white, and two thirds of a blue sky are above it: shown as it is,
## the whole picture would glare. So the colours stay as they are on an ordinary screen, and only the sun, lava, shining metal and the
## like go beyond white.

const GAIN := 1.5              # 2.5 times as bright as white at most

static var test := false        # tests: also on a screen that has no HDR
static var _one: HdShine
var _rd: RenderingDevice
var _shader := RID()
var _pipe := RID()


## The one for all cameras, null when this program does not run in HDR.
static func needed() -> HdShine:
	if not (test or GfxHdr.started()) or RenderingServer.get_rendering_device() == null or RenderingServer.get_current_rendering_method() != "forward_plus": return null
	if _one == null: _one = HdShine.new()
	return _one


func _init() -> void:
	effect_callback_type = EFFECT_CALLBACK_TYPE_POST_TRANSPARENT
	_rd = RenderingServer.get_rendering_device()
	_shader = _rd.shader_create_from_spirv((load("res://scripts/core/hd/render/shaders/hd_shine.glsl") as RDShaderFile).get_spirv())
	_pipe = _rd.compute_pipeline_create(_shader)


func _render_callback(_type: int, data: RenderData) -> void:
	var b := data.get_render_scene_buffers() as RenderSceneBuffersRD
	if b == null: return
	var size := b.get_internal_size()
	var u := RDUniform.new()
	u.uniform_type = RenderingDevice.UNIFORM_TYPE_IMAGE
	u.binding = 0
	u.add_id(b.get_color_layer(0))
	var values := PackedInt32Array([size.x, size.y]).to_byte_array() + PackedFloat32Array([GAIN, 0.0]).to_byte_array()
	var list := _rd.compute_list_begin()
	_rd.compute_list_bind_compute_pipeline(list, _pipe)
	_rd.compute_list_bind_uniform_set(list, UniformSetCacheRD.get_cache(_shader, 0, [u]), 0)
	_rd.compute_list_set_push_constant(list, values, values.size())
	_rd.compute_list_dispatch(list, ceili(size.x / 8.0), ceili(size.y / 8.0), 1)
	_rd.compute_list_end()


func _notification(what: int) -> void:
	if what != NOTIFICATION_PREDELETE or _rd == null: return
	for r: RID in [_pipe, _shader]:
		if r.is_valid(): _rd.free_rid(r)
