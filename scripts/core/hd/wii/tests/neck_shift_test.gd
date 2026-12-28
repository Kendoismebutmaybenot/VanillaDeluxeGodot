extends SceneTree
## Synthetic regression test for the offsets shared by a body and its head.
## Run with: Godot --headless --path . --script res://scripts/core/hd/wii/tests/neck_shift_test.gd

const LivePose := preload("../live_pose.gd")
const Model := preload("../model.gd")
const Data := preload("../model_data.gd")

var failures := 0


func check(actual: Vector3, expected: Vector3, label: String) -> void:
	if not actual.is_equal_approx(expected):
		failures += 1
		printerr(label, ": ", actual, " != ", expected)


func _initialize() -> void:
	var data := Data.new()
	data.bone_name = PackedStringArray(["skl_root", "spin", "face_1"])
	data.bone_parent = PackedInt32Array([-1, 0, 1])
	data.bind_inv = [Transform3D.IDENTITY, Transform3D.IDENTITY, Transform3D.IDENTITY]
	var model := Model.new()
	model.data = data
	var pose := LivePose.new()
	pose.model = model
	pose._partner = PackedInt32Array([0, 1, 2])
	pose._more = PackedVector3Array([Vector3.ZERO, Vector3(1, 2, 3), Vector3(4, 0, 0)])
	pose._w = 9
	pose._data.resize(9 * 4 * LivePose.ROWS)
	var bones := PackedFloat32Array()
	bones.resize(3 * 24)
	for i in 3:
		for t in 2:
			var basis := Basis(Vector3.BACK, PI / 2.0) if i == 0 and t == 1 else Basis.IDENTITY
			var at := i * 24 + t * 12
			for k in 3:
				bones[at + k] = basis.x[k]
				bones[at + 3 + k] = basis.y[k]
				bones[at + 6 + k] = basis.z[k]
	pose._row(LivePose.LAST, bones, 12, Vector3.ZERO)
	pose._row(LivePose.NOW, bones, 0, Vector3.ZERO)
	check(pose.neck_shift[0], Vector3(2, 1, 3), "previous neck offset")
	check(pose.neck_shift[1], Vector3(5, 2, 3), "current neck offset")
	# hanging by the hands: all of it goes up until the wrist is where the DS has it
	data.bone_name = PackedStringArray(["skl_root", "wrist_l1", "face_1"])
	pose.neck_shift = [Vector3.ZERO, Vector3.ZERO]
	pose._row(LivePose.NOW, bones, 0, Vector3.ZERO, true)
	check(Vector3(pose._data[(LivePose.NOW * 9 + 3) * 4 + 3], pose._data[(LivePose.NOW * 9 + 3) * 4 + 7], pose._data[(LivePose.NOW * 9 + 3) * 4 + 11]), Vector3(1, 0, 3), "the hand that holds on")
	check(pose.neck_shift[1], Vector3(5, 0, 3), "the head goes with it")
	pose._single = true
	pose.neck_shift = [Vector3.ZERO, Vector3.ZERO]
	pose._row(LivePose.NOW, bones, 0, Vector3.ZERO)
	check(pose.neck_shift[1], Vector3.ZERO, "single parts do not provide body offsets")
	pose.free()
	print("neck shift test: ", failures, " failed")
	quit(1 if failures else 0)
