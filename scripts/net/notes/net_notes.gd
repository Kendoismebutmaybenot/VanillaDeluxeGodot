class_name NetNotes
extends Node
## Small notes between friends who share a code of six letters, without a server: they lie for a while in the public address book that
## file sharing programs keep together (Mainline DHT, BEP 5 and 44). A note is encrypted with a key made from the code, and also its
## place in the book comes from the code, so without it nobody finds or reads it. Notes are only words, NetProviderDirect gives them a
## meaning. Nothing goes out before put() or seek() is called, and nothing any more after stop().
##
##   notes.put(code, "host", text)           stays there until stop(), again with another text: that one counts
##   notes.seek(code, "host", done)          done.call(text) for every new text that is found
##                                           It also learns the way there: put() for the same place is quick afterwards
##   notes.trouble()                         "" or "blocked": nobody in the book answers, a network can forbid it

const LETTERS := "23456789ABCDEFGHJKMNPQRSTUVWXYZ"      # none that look alike
const LENGTH := 6
const FIRST := [["router.bittorrent.com", 6881], ["dht.transmissionbt.com", 6881], ["router.utorrent.com", 6881], ["dht.libtorrent.org", 25401]]
const KNOWN := "user://net_nodes.txt"     # places in the book that answered last time
const ROUNDS := 40000                     # makes it slow to try out all codes: about a tenth of a second each
const SIDE := 8                           # a note is searched until the eight places nearest to it have answered
const COPIES := 12                        # and written to some more
const LOOK := 16                          # so many are asked again and again while a note is waited for
const AT_ONCE := 8
const PATIENCE := 1500                    # milliseconds for one answer
const SLOW := 350                         # after that others are asked, too
const SILENT := 9000                      # so long without any answer: blocked

static var first := FIRST                 # tests use a book of their own
static var known_file := KNOWN

var log_lines := PackedStringArray()      # for reports: numbers only, no addresses and no codes
var answers := 0

var _udp := PacketPeerUDP.new()
var _open := false
var _me := PackedByteArray()
var _notes := []
var _asked := {}                          # number of a question -> [search, node, time]
var _next := 0
var _names := []                          # [number in the engine's queue, port]
var _good := {}                           # "address:port" -> true
var _began := 0
var _last_answer := 0


class Place:
	var id: PackedByteArray
	var far: PackedByteArray              # distance to what is searched
	var ip: String
	var port: int
	var state := 0                        # 0 new, 1 asked, 2 answered, 3 silent
	var since := 0
	var token := PackedByteArray()


class Note:
	var code := ""
	var what := ""
	var text := ""
	var writes := false
	var done := Callable()
	var ready := false                    # its keys are there
	var task := -1
	var target := PackedByteArray()
	var public := PackedByteArray()
	var value := PackedByteArray()
	var signature := PackedByteArray()
	var number := 0
	var key := PackedByteArray()
	var places: Array[Place] = []
	var seen := {}
	var busy := false                     # a search is running
	var began := 0
	var found_at := 0
	var next_at := 0
	var best := -1                        # newest number that was found
	var found := PackedByteArray()
	var told := ""
	var stored := 0
	var turns := 0
	var wrote := 0
	var quick := false                    # only the places that are known already


static func new_code() -> String:
	var out := ""
	for b in Crypto.new().generate_random_bytes(64):
		if b < LETTERS.length() * 8 and out.length() < LENGTH: out += LETTERS[b % LETTERS.length()]
	return out if out.length() == LENGTH else new_code()


## The code in what somebody typed or copied, "" = there is none. Spaces and lines between the letters do not matter.
static func find_code(text: String) -> String:
	var t := text.strip_edges().to_upper().replace(" ", "").replace("-", "")
	if t.length() != LENGTH: return ""
	for c in t: if not c in LETTERS: return ""
	return t


# ---------------------------------------------------------------- what others call
func put(code: String, what: String, text: String) -> void:
	var n := _find(code, what, true)
	if n and n.text == text: return
	if n: _drop(n)
	n = Note.new()
	n.code = code; n.what = what; n.text = text; n.writes = true
	var before := _find(code, what, false)
	if before:
		for p: Place in before.places: if p.state == 2: n.places.append(p)
	_begin(n)


func seek(code: String, what: String, done: Callable) -> void:
	if _find(code, what, false): return
	var n := Note.new()
	n.code = code; n.what = what; n.done = done
	_begin(n)


func forget(code: String, what: String) -> void:
	for n: Note in _notes.duplicate(): if n.code == code and n.what == what: _drop(n)


func stop() -> void:
	for n: Note in _notes.duplicate(): _drop(n)
	if _open:
		_remember()
		_udp.close()
	_open = false
	_asked.clear()


## The last word about a note: it is written over, then this node ends by itself. The book keeps notes for up to two hours.
func say_goodbye(code: String, what: String, text: String) -> void:
	for n: Note in _notes.duplicate(): if n.code != code or n.what != what: _drop(n)
	put(code, what, text)
	var end := Time.get_ticks_msec() + 6000
	while is_inside_tree() and Time.get_ticks_msec() < end and stored(code, what) < COPIES: await get_tree().process_frame
	stop()
	queue_free()


## A note that was written lies at so many places. 0 = not yet.
func stored(code: String, what: String) -> int:
	var n := _find(code, what, true)
	return n.stored if n else 0


func trouble() -> String:
	return "blocked" if _open and answers == 0 and Time.get_ticks_msec() - _began > SILENT else ""


func _exit_tree() -> void: stop()


# ---------------------------------------------------------------- notes
func _find(code: String, what: String, writes: bool) -> Note:
	for n: Note in _notes: if n.code == code and n.what == what and n.writes == writes: return n
	return null


func _begin(n: Note) -> void:
	_start()
	_notes.append(n)
	n.task = WorkerThreadPool.add_task(func() -> void: _make(n))


func _drop(n: Note) -> void:
	if n.task >= 0: WorkerThreadPool.wait_for_task_completion(n.task)
	n.task = -1
	n.done = Callable()
	_notes.erase(n)
	for k: int in _asked.keys(): if _asked[k][0] == n: _asked.erase(k)


static func _hash(d: PackedByteArray, how := HashingContext.HASH_SHA256) -> PackedByteArray:
	var h := HashingContext.new()
	h.start(how); h.update(d)
	return h.finish()

static var _roots := {}                   # code -> what all its keys are made from
static var _lock := Mutex.new()

static func _root(code: String) -> PackedByteArray:
	_lock.lock()
	var r: PackedByteArray = _roots.get(code, PackedByteArray())
	_lock.unlock()
	if r.size(): return r
	var name := ("Vanilla Deluxe room " + code).to_utf8_buffer()
	r = _hash(name)
	for i in ROUNDS: r = _hash(r + name)
	_lock.lock(); _roots[code] = r; _lock.unlock()
	return r


## On a thread: the keys, and for a note to write everything that is sent.
static func _make(n: Note) -> void:
	var c := Crypto.new()
	var root := _root(n.code)
	var seed := c.hmac_digest(HashingContext.HASH_SHA256, root, ("place " + n.what).to_utf8_buffer())
	n.key = c.hmac_digest(HashingContext.HASH_SHA256, root, ("words " + n.what).to_utf8_buffer())
	n.public = NetSign.public_key(seed)
	n.target = _hash(n.public, HashingContext.HASH_SHA1)
	if n.writes:
		n.value = close(n.text, n.key)
		n.number = int(Time.get_unix_time_from_system() * 1000.0)
		n.signature = NetSign.sign(seed, n.public, ("3:seqi%de1:v" % n.number).to_ascii_buffer() + _pack(n.value))
	n.ready = true


static func close(text: String, key: PackedByteArray) -> PackedByteArray:
	var c := Crypto.new()
	var plain := text.to_utf8_buffer()
	var fill := 16 - plain.size() % 16
	for i in fill: plain.append(fill)
	var start := c.generate_random_bytes(16)
	var aes := AESContext.new()
	aes.start(AESContext.MODE_CBC_ENCRYPT, _hash(key + PackedByteArray([1])), start)
	var out := start + aes.update(plain)
	aes.finish()
	return out + c.hmac_digest(HashingContext.HASH_SHA256, _hash(key + PackedByteArray([2])), out)


## "" when it was not closed with this key.
static func unlock(d: PackedByteArray, key: PackedByteArray) -> String:
	if d.size() < 64 or d.size() % 16 != 0: return ""
	var c := Crypto.new()
	var body := d.slice(0, d.size() - 32)
	if not c.constant_time_compare(c.hmac_digest(HashingContext.HASH_SHA256, _hash(key + PackedByteArray([2])), body), d.slice(d.size() - 32)): return ""
	var aes := AESContext.new()
	aes.start(AESContext.MODE_CBC_DECRYPT, _hash(key + PackedByteArray([1])), body.slice(0, 16))
	var plain := aes.update(body.slice(16))
	aes.finish()
	var fill := plain[-1]
	return plain.slice(0, plain.size() - fill).get_string_from_utf8() if fill in range(1, 17) else ""


# ---------------------------------------------------------------- the book
func _start() -> void:
	if _open: return
	_open = _udp.bind(0) == OK
	_me = Crypto.new().generate_random_bytes(20)
	_began = Time.get_ticks_msec()
	answers = 0
	for f: Array in first:
		if (f[0] as String).is_valid_ip_address(): _good["%s:%d" % f] = true
		else: _names.append([IP.resolve_hostname_queue_item(f[0], IP.TYPE_IPV4), f[1]])
	if FileAccess.file_exists(known_file):
		for l in FileAccess.get_file_as_string(known_file).split("\n", false).slice(0, 60):
			var a := l.rsplit(":", true, 1)
			if a.size() == 2 and a[0].is_valid_ip_address(): _good[l] = true


func _remember() -> void:
	if _good.size() < 8 or first != FIRST: return
	var f := FileAccess.open(known_file, FileAccess.WRITE)
	if f: f.store_string("\n".join(_good.keys().slice(-60)))


func _process(_delta: float) -> void:
	if not _open: return
	var now := Time.get_ticks_msec()
	for q: Array in _names.duplicate():
		var s := IP.get_resolve_item_status(q[0])
		if s == IP.RESOLVER_STATUS_WAITING: continue
		if s == IP.RESOLVER_STATUS_DONE and IP.get_resolve_item_address(q[0]) != "": _good["%s:%d" % [IP.get_resolve_item_address(q[0]), q[1]]] = true
		IP.erase_resolve_item(q[0])
		_names.erase(q)
	for i in 200:
		if _udp.get_available_packet_count() == 0: break
		var d := _udp.get_packet()
		_take(d, _udp.get_packet_ip(), _udp.get_packet_port())
	for k: int in _asked.keys():
		if now - int(_asked[k][2]) > PATIENCE:
			var p: Place = _asked[k][1]
			if p and p.state == 1: p.state = 3
			_asked.erase(k)
	for n: Note in _notes.duplicate():
		if n.task >= 0:
			if not WorkerThreadPool.is_task_completed(n.task): continue
			WorkerThreadPool.wait_for_task_completion(n.task)
			n.task = -1
		if n.ready and _good.size(): _go_on(n, now)


func _go_on(n: Note, now: int) -> void:
	if not n.busy:
		if now < n.next_at: return
		n.busy = true
		n.began = now
		n.found_at = 0
		# The nearest places of the last time are asked again, and some others in case they are gone
		var near := n.places.filter(func(p: Place) -> bool: return p.state == 2).slice(0, LOOK)
		n.turns += 1
		n.quick = near.size() >= LOOK and n.turns % 6 != 0
		n.places.assign(near); n.seen.clear()
		for p: Place in near: p.state = 0; n.seen["%s:%d" % [p.ip, p.port]] = true
		if near.size() < SIDE:
			for a: String in _good.keys().slice(-16): _ask(n, null, a.get_slice(":", 0), int(a.get_slice(":", 1)))
	# From the nearest outwards. Who does not answer soon is not waited for: the next one takes his turn, and his answer still counts
	var asked := 0
	var best := 0
	var open := 0                         # among the nearest: not asked, or asked just now
	for p: Place in n.places:
		if p.state == 1 and now - p.since <= SLOW: asked += 1
	for p: Place in n.places:
		if p.state == 3 or p.state == 1 and now - p.since > SLOW: continue
		best += 1
		if best > (LOOK if n.quick else SIDE): break
		if p.state != 2: open += 1
		if p.state == 0 and (asked < AT_ONCE or n.quick):
			p.state = 1
			p.since = now
			asked += 1
			_ask(n, p, p.ip, p.port)
	var over := best >= SIDE and open == 0 or n.quick and now - n.began > 600 or now - n.began > 7000 or n.found_at > 0 and now - n.found_at > 250
	if not over:
		if n.writes and now - n.wrote > 800 and now - n.began > 800:      # the places that are known so far, so that it can be found early
			n.wrote = now
			_write(n, now)
		return
	n.busy = false
	if n.writes: _store(n, now)
	else: _tell(n, now)


## The question for a note: get it, and who is nearer to it. place null: one of the first ones, who may only know the way.
func _ask(n: Note, place: Place, ip: String, port: int) -> void:
	_next = _next + 1 & 0xffff
	var what := "get" if place else "find_node"
	_asked[_next] = [n, place, Time.get_ticks_msec(), true]
	_send({"a": {"id": _me, "target": n.target}, "q": what, "ro": 1, "t": _two(_next), "y": "q"}, ip, port)


func _write(n: Note, now: int) -> int:
	var near := n.places.filter(func(p: Place) -> bool: return p.state == 2 and p.token.size() > 0).slice(0, COPIES)
	for p: Place in near:
		_next = _next + 1 & 0xffff
		_asked[_next] = [n, null, now, false]
		_send({"a": {"id": _me, "k": n.public, "seq": n.number, "sig": n.signature, "token": p.token, "v": n.value}, "q": "put", "ro": 1, "t": _two(_next), "y": "q"}, p.ip, p.port)
	return near.size()


func _store(n: Note, now: int) -> void:
	n.stored = 0
	var many := _write(n, now)
	n.next_at = now + (30000 if many >= SIDE / 2 else 1500)
	_say("%s written to %d places after %d ms" % [n.what.get_slice(" ", 0), many, now - n.began])


func _tell(n: Note, now: int) -> void:
	n.next_at = now + 700
	if n.found.is_empty(): return
	var text := unlock(n.found, n.key)
	n.found = PackedByteArray()
	if text == "" or text == n.told: return
	n.told = text
	_say("%s found after %d ms" % [n.what.get_slice(" ", 0), now - n.began])
	if n.done.is_valid(): n.done.call(text)


func _say(line: String) -> void: log_lines.append("%.1f %s" % [(Time.get_ticks_msec() - _began) / 1000.0, line])


func _take(d: PackedByteArray, ip: String, port: int) -> void:
	var at := [0]
	var m = _read(d, at)
	if not m is Dictionary or not m.get("t") is PackedByteArray or m.t.size() != 2: return
	var number: int = m.t[0] << 8 | m.t[1]
	if not _asked.has(number): return
	var q: Array = _asked[number]
	var n: Note = q[0]; var p: Place = q[1]
	if p and (p.ip != ip or p.port != port): return
	_asked.erase(number)
	answers += 1
	var r = m.get("r")
	if not r is Dictionary:                               # it does not keep notes. It may still know others
		if p:
			p.state = 2
			_next = _next + 1 & 0xffff
			_asked[_next] = [n, null, Time.get_ticks_msec(), true]
			_send({"a": {"id": _me, "target": n.target}, "q": "find_node", "ro": 1, "t": _two(_next), "y": "q"}, ip, port)
		return
	_good.erase("%s:%d" % [ip, port]); _good["%s:%d" % [ip, port]] = true
	if not q[3]:                                          # a note was kept
		n.stored += 1
		return
	if p:
		p.state = 2
		if r.get("token") is PackedByteArray: p.token = r.token
	if r.get("v") is PackedByteArray and r.get("k") is PackedByteArray and r.k == n.public and r.get("seq") is int and not n.writes:
		if n.found_at == 0: n.found_at = Time.get_ticks_msec()
		if r.seq > n.best and unlock(r.v, n.key) != "":
			n.best = r.seq
			n.found = r.v
	if r.get("nodes") is PackedByteArray: _more(n, r.nodes)


func _more(n: Note, list: PackedByteArray) -> void:
	for i in mini(list.size() / 26, 32):
		var o := i * 26
		var p := Place.new()
		p.ip = "%d.%d.%d.%d" % [list[o + 20], list[o + 21], list[o + 22], list[o + 23]]
		p.port = list[o + 24] << 8 | list[o + 25]
		var name := "%s:%d" % [p.ip, p.port]
		if p.port == 0 or n.seen.has(name) or not _is_public(p.ip): continue
		n.seen[name] = true
		p.id = list.slice(o, o + 20)
		p.far.resize(20)
		for k in 20: p.far[k] = p.id[k] ^ n.target[k]
		var at := n.places.bsearch_custom(p, _nearer)
		n.places.insert(at, p)
	if n.places.size() > 120: n.places.resize(120)


static func _nearer(a: Place, b: Place) -> bool:
	for k in 20: if a.far[k] != b.far[k]: return a.far[k] < b.far[k]
	return false


static func _is_public(ip: String) -> bool:
	if first != FIRST: return true
	var a := ip.split(".")
	var x := int(a[0]); var y := int(a[1])
	return not (x in [0, 10, 127] or x >= 224 or x == 192 and y == 168 or x == 172 and y in range(16, 32) or x == 169 and y == 254 or x == 100 and y in range(64, 128))


# ---------------------------------------------------------------- how the book writes: bencode
static func _two(n: int) -> PackedByteArray: return PackedByteArray([n >> 8 & 255, n & 255])


func _send(m: Dictionary, ip: String, port: int) -> void:
	if _udp.set_dest_address(ip, port) == OK: _udp.put_packet(_pack(m))


static func _pack(v: Variant) -> PackedByteArray:
	if v is int: return ("i%de" % v).to_ascii_buffer()
	if v is String: v = (v as String).to_ascii_buffer()
	if v is PackedByteArray: return ("%d:" % v.size()).to_ascii_buffer() + v
	var out := "d".to_ascii_buffer()
	var keys: Array = v.keys(); keys.sort()
	for k: String in keys: out += _pack(k) + _pack(v[k])
	out.append(101)
	return out


## One thing at at[0], which moves on. null: not readable. Words are bytes, the names in a dictionary are Strings.
static func _read(d: PackedByteArray, at: Array, deep := 0) -> Variant:
	if at[0] >= d.size() or deep > 5: return null
	var c := d[at[0]]
	if c == 105:                                           # i..e
		var end := d.find(101, at[0])
		if end < 0 or end - at[0] > 21: return null
		var s := d.slice(at[0] + 1, end).get_string_from_ascii()
		at[0] = end + 1
		return int(s) if s.is_valid_int() else null
	if c == 100 or c == 108:                               # d..e, l..e
		at[0] += 1
		var map := {}; var list := []
		while at[0] < d.size() and d[at[0]] != 101:
			var a = _read(d, at, deep + 1)
			if a == null: return null
			if c == 108: list.append(a); continue
			var b = _read(d, at, deep + 1)
			if b == null or not a is PackedByteArray: return null
			map[a.get_string_from_ascii()] = b
		at[0] += 1
		return map if c == 100 else list
	var colon := d.find(58, at[0])
	if colon < 0 or colon - at[0] > 5: return null
	var size := d.slice(at[0], colon).get_string_from_ascii()
	if not size.is_valid_int() or int(size) < 0 or colon + 1 + int(size) > d.size(): return null
	at[0] = colon + 1 + int(size)
	return d.slice(colon + 1, at[0])
