class_name GfxHdr
extends RefCounted
## HDR: light that is brighter than white, on a screen that Windows runs in HDR mode. Menus and the pictures of the DS stay as they are.
##
## The engine can do it only with Direct3D 12, and chooses that when it starts (GfxStart). Ray tracing and DLSS need Vulkan, so it is one
## or the other. The 3D styles have it; the picture of the DS has nothing brighter than white.

static var test_screen := -1        # tests: 1 an ordinary screen, 2 one in HDR mode


## Windows has switched this screen to HDR.
static func on_screen() -> bool:
	if test_screen >= 0: return test_screen == 2
	if GfxStart.is_small(): return false             # built-in graphics have enough to do
	if DisplayServer.get_name() == "headless" or not CoreNative.available() or not ClassDB.class_exists(&"NsmbScreen"): return false
	var at := DisplayServer.window_get_position() + DisplayServer.window_get_size() / 2
	var light: PackedFloat64Array = ClassDB.instantiate(&"NsmbScreen").light(at)
	return light.size() == 2 and light[0] == 2.0


## This start was made for it.
static func started() -> bool: return ProjectSettings.get_setting("display/window/hdr/request_hdr_output", false)


## The picture on the screen is HDR now.
static func runs() -> bool: return DisplayServer.get_name() != "headless" and DisplayServer.window_is_hdr_output_enabled()


## Asked once, on a screen that has it, in a 3D style, and not when ray tracing or DLSS would be lost.
static func should_ask() -> bool:
	return not CoreOptions.hdr() and not CoreOptions.hdr_asked() and CoreOptions.rays() == 0 and CoreOptions.upscale() == 0 and on_screen()
