extends Node
## A small web server on this PC in the place of GitHub, for the tests of Updater: files by their path. "cut": the connection ends after so many bytes,
## "slow": bytes per picture.

var files := {}                 # "/name" -> PackedByteArray
var on := {}                    # "/name" -> the address one is sent on to
var cut := -1
var slow := 1 << 20
var asked := []
var _server := TCPServer.new()
var _open := []                 # [stream, what is still to be sent, sent]


func start() -> int:
	for i in 20:
		var port := randi_range(20000, 40000)
		if _server.listen(port, "127.0.0.1") == OK: return port
	return 0


func stop() -> void:
	_open.clear()
	_server.stop()


func _process(_delta: float) -> void:
	while _server.is_connection_available(): _open.append([_server.take_connection(), PackedByteArray(), -1, ""])
	for c: Array in _open.duplicate():
		var s: StreamPeerTCP = c[0]
		s.poll()
		if s.get_status() != StreamPeerTCP.STATUS_CONNECTED:
			_open.erase(c)
			continue
		if c[2] < 0:
			if s.get_available_bytes() > 0: c[3] += s.get_utf8_string(s.get_available_bytes())
			if not "\r\n\r\n" in c[3]: continue
			var path: String = c[3].get_slice(" ", 1)
			asked.append(path)
			var body: PackedByteArray = files.get(path, PackedByteArray())
			if on.has(path):
				c[1] = ("HTTP/1.1 302 Found\r\nLocation: %s\r\nContent-Length: 0\r\nConnection: close\r\n\r\n" % on[path]).to_utf8_buffer()
				c[2] = 0
				continue
			c[1] = ("HTTP/1.1 %s\r\nContent-Length: %d\r\nConnection: close\r\n\r\n" % ["200 OK" if files.has(path) else "404 Not Found", body.size()]).to_utf8_buffer() + body
			c[2] = 0
		if cut >= 0 and c[2] >= cut:
			s.disconnect_from_host()
			_open.erase(c)
			continue
		var part: PackedByteArray = c[1].slice(c[2], mini(c[2] + slow, c[1].size() if cut < 0 else mini(cut, c[1].size())))
		if part.is_empty(): continue
		var r := s.put_partial_data(part)
		if r[0] == OK: c[2] += r[1]
