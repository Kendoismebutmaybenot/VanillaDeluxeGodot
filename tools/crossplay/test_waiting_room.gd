extends SceneTree
## Headless live relay test. Run with Godot 4.8 --headless --audio-driver Dummy
## --max-fps 60 --script res://tools/crossplay/test_waiting_room.gd
const Session = preload("../portable/crossplay.gd")

func _initialize() -> void:
	call_deferred("test")

func test() -> void:
	var host = Session.new()
	var guest = Session.new()
	host.open(true, "", 1, false, false)
	var deadline := Time.get_ticks_msec() + 15000
	while host.seat < 0 and host.problem.is_empty() and Time.get_ticks_msec() < deadline:
		host.poll(1.0 / 60)
		await process_frame
	if host.seat != 0:
		printerr("Unable to open waiting room: ", host.problem)
		host.close()
		quit(2)
		return

	# Queue a heartbeat, then leave the pong unread for more than one interval.
	var interval: float = host.wire.heartbeat_interval
	OS.delay_msec(5600)
	host.poll(1.0 / 60)
	OS.delay_msec(6200)
	host.poll(1.0 / 60)
	if host.problem.is_empty():
		guest.open(false, host.code, 1, false, false)
		deadline = Time.get_ticks_msec() + 15000
		while Time.get_ticks_msec() < deadline:
			host.poll(1.0 / 60)
			guest.poll(1.0 / 60)
			if host.ready and guest.ready or not host.problem.is_empty() or not guest.problem.is_empty():
				break
			await process_frame
	var ok: bool = host.ready and guest.ready and guest.seat == 1 and host.seat == 0 \
			and host.wire.heartbeat_interval == interval and host.problem.is_empty() and guest.problem.is_empty()
	if ok:
		print("PASS: guest joined after delayed heartbeat processing")
	else:
		printerr("Waiting room failed: ", host.problem, " ", guest.problem)
	host.close()
	guest.close()
	quit(0 if ok else 1)
