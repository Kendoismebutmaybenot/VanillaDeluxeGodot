class_name GfxCard
## What single families of graphics cards cannot do.

static var test_name := ""            # for tests: another card's name
static var _old_radeon := RegEx.create_from_string("RX ?(4[5-8]0|5[3-9]0)X?(?![0-9])|\\bR[5-9] (M?[23][0-9]{2}|Graphics)|\\bHD [78][0-9]{3}")


static func name() -> String: return test_name if test_name != "" else RenderingServer.get_video_adapter_name()


## No card draws, the processor does: 9 pictures a second in the menu (report of 28 Dec). Either the card is too old for Vulkan and Direct3D 12,
## or its driver is not there. From here nobody can tell which.
static func none() -> bool:
	if test_name == "" and RenderingServer.get_video_adapter_type() == RenderingDevice.DEVICE_TYPE_CPU: return true
	return ["Basic Render", "llvmpipe", "SwiftShader"].any(func(n: String) -> bool: return n in name())


## AMD's cards up to 2018 (RX 400, RX 500 and before): with MSAA and an effect that reads the depth, for example the soft shadows in corners,
## every evenly covered square of 8 x 8 dots stays empty. Most of the ground was gone (report of 28 Dec from an RX 570). The driver gets no
## updates any more, and the engine knows it: github.com/godotengine/godot/issues/61415.
static func msaa_breaks() -> bool: return _old_radeon.search(name()) != null


## Smooth edges for this picture: MSAA, or on these cards SMAA, which looks at the finished picture.
static func set_edges(viewport: Viewport, msaa: Viewport.MSAA) -> void:
	var other := msaa != Viewport.MSAA_DISABLED and msaa_breaks()
	viewport.msaa_3d = Viewport.MSAA_DISABLED if other else msaa
	if msaa_breaks(): viewport.screen_space_aa = Viewport.SCREEN_SPACE_AA_SMAA if other else Viewport.SCREEN_SPACE_AA_DISABLED
