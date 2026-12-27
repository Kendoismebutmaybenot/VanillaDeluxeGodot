class_name NetSign
## Ed25519 signatures (RFC 8032) and the SHA-512 they need, after TweetNaCl (public domain). The engine has neither. A signature takes
## some tenths of a second here: only for the small notes of NetNotes, on a thread.

const K: Array[int] = [
	4794697086780616226, 8158064640168781261, -5349999486874862801, -1606136188198331460,
	4131703408338449720, 6480981068601479193, -7908458776815382629, -6116909921290321640,
	-2880145864133508542, 1334009975649890238, 2608012711638119052, 6128411473006802146,
	8268148722764581231, -9160688886553864527, -7215885187991268811, -4495734319001033068,
	-1973867731355612462, -1171420211273849373, 1135362057144423861, 2597628984639134821,
	3308224258029322869, 5365058923640841347, 6679025012923562964, 8573033837759648693,
	-7476448914759557205, -6327057829258317296, -5763719355590565569, -4658551843659510044,
	-4116276920077217854, -3051310485924567259, 489312712824947311, 1452737877330783856,
	2861767655752347644, 3322285676063803686, 5560940570517711597, 5996557281743188959,
	7280758554555802590, 8532644243296465576, -9096487096722542874, -7894198246740708037,
	-6719396339535248540, -6333637450476146687, -4446306890439682159, -4076793802049405392,
	-3345356375505022440, -2983346525034927856, -860691631967231958, 1182934255886127544,
	1847814050463011016, 2177327727835720531, 2830643537854262169, 3796741975233480872,
	4115178125766777443, 5681478168544905931, 6601373596472566643, 7507060721942968483,
	8399075790359081724, 8693463985226723168, -8878714635349349518, -8302665154208450068,
	-8016688836872298968, -6606660893046293015, -4685533653050689259, -4147400797238176981,
	-3880063495543823972, -3348786107499101689, -1523767162380948706, -757361751448694408,
	500013540394364858, 748580250866718886, 1242879168328830382, 1977374033974150939,
	2944078676154940804, 3659926193048069267, 4368137639120453308, 4836135668995329356,
	5532061633213252278, 6448918945643986474, 6902733635092675308, 7801388544844847127]
const H: Array[int] = [7640891576956012808, -4942790177534073029, 4354685564936845355, -6534734903238641935, 5840696475078001361, -7276294671716946913, 2270897969802886507, 6620516959819538809]
const D2: Array[int] = [61785, 9906, 39828, 60374, 45398, 33411, 5274, 224, 53552, 61171, 33010, 6542, 64743, 22239, 55772, 9222]
const X: Array[int] = [54554, 36645, 11616, 51542, 42930, 38181, 51040, 26924, 56412, 64982, 57905, 49316, 21502, 52590, 14035, 8553]
const Y: Array[int] = [26200, 26214, 26214, 26214, 26214, 26214, 26214, 26214, 26214, 26214, 26214, 26214, 26214, 26214, 26214, 26214]
const L: Array[int] = [237, 211, 245, 92, 26, 99, 18, 88, 214, 156, 247, 162, 222, 249, 222, 20, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 16]


static func _r(x: int, n: int) -> int: return (x >> n & (1 << (64 - n)) - 1) | x << (64 - n)

static func sha512(m: PackedByteArray) -> PackedByteArray:
	var h := H.duplicate()
	var d := m.duplicate()
	d.append(128)
	while d.size() % 128 != 112: d.append(0)
	for i in 8: d.append(0)
	for i in 8: d.append(m.size() * 8 >> (56 - 8 * i) & 255)
	var w := PackedInt64Array(); w.resize(80)
	for at in range(0, d.size(), 128):
		for i in 16:
			var v := 0
			for k in 8: v = v << 8 | d[at + i * 8 + k]
			w[i] = v
		for i in range(16, 80):
			var a := w[i - 15]; var b := w[i - 2]
			w[i] = w[i - 16] + (_r(a, 1) ^ _r(a, 8) ^ (a >> 7 & (1 << 57) - 1)) + w[i - 7] + (_r(b, 19) ^ _r(b, 61) ^ (b >> 6 & (1 << 58) - 1))
		var s := h.duplicate()
		for i in 80:
			var e: int = s[4]; var a: int = s[0]
			var t: int = s[7] + (_r(e, 14) ^ _r(e, 18) ^ _r(e, 41)) + ((e & s[5]) ^ (~e & s[6])) + K[i] + w[i]
			var u: int = (_r(a, 28) ^ _r(a, 34) ^ _r(a, 39)) + ((a & s[1]) ^ (a & s[2]) ^ (s[1] & s[2]))
			s[7] = s[6]; s[6] = s[5]; s[5] = e; s[4] = s[3] + t; s[3] = s[2]; s[2] = s[1]; s[1] = a; s[0] = t + u
		for i in 8: h[i] += s[i]
	var out := PackedByteArray()
	for v: int in h: for i in 8: out.append(v >> (56 - 8 * i) & 255)
	return out


# ---- numbers modulo 2^255 - 19, 16 parts of 16 bits
static func _carry(o: PackedInt64Array) -> void:
	for i in 16:
		o[i] += 65536
		var c := o[i] >> 16
		if i < 15: o[i + 1] += c - 1
		else: o[0] += 38 * (c - 1)
		o[i] -= c << 16

static func _mul(a: PackedInt64Array, b: PackedInt64Array) -> PackedInt64Array:
	var t := PackedInt64Array(); t.resize(31)
	for i in 16:
		var v := a[i]
		for j in 16: t[i + j] += v * b[j]
	for i in 15: t[i] += 38 * t[i + 16]
	t.resize(16)
	_carry(t); _carry(t)
	return t

static func _plus(a: PackedInt64Array, b: PackedInt64Array) -> PackedInt64Array:
	var o := a.duplicate()
	for i in 16: o[i] += b[i]
	return o

static func _less(a: PackedInt64Array, b: PackedInt64Array) -> PackedInt64Array:
	var o := a.duplicate()
	for i in 16: o[i] -= b[i]
	return o

static func _one_over(a: PackedInt64Array) -> PackedInt64Array:
	var c := a.duplicate()
	for n in range(253, -1, -1):
		c = _mul(c, c)
		if n != 2 and n != 4: c = _mul(c, a)
	return c

static func _bytes(n: PackedInt64Array) -> PackedByteArray:
	var t := n.duplicate()
	for i in 3: _carry(t)
	for k in 2:
		var m := t.duplicate()
		m[0] = t[0] - 0xffed
		for i in range(1, 15):
			m[i] = t[i] - 0xffff - (m[i - 1] >> 16 & 1)
			m[i - 1] &= 0xffff
		m[15] = t[15] - 0x7fff - (m[14] >> 16 & 1)
		var under := m[15] >> 16 & 1
		m[14] &= 0xffff
		if under == 0: t = m
	var out := PackedByteArray()
	for i in 16: out.append(t[i] & 255); out.append(t[i] >> 8 & 255)
	return out


# ---- points: [x, y, z, t]
static func _add(p: Array, q: Array) -> Array:
	var a := _mul(_less(p[1], p[0]), _less(q[1], q[0]))
	var b := _mul(_plus(p[0], p[1]), _plus(q[0], q[1]))
	var c := _mul(_mul(p[3], q[3]), PackedInt64Array(D2))
	var d := _mul(p[2], q[2])
	d = _plus(d, d)
	var e := _less(b, a); var f := _less(d, c); var g := _plus(d, c); var h := _plus(b, a)
	return [_mul(e, f), _mul(h, g), _mul(g, f), _mul(e, h)]

static func _number(first: int) -> PackedInt64Array:
	var o := PackedInt64Array(); o.resize(16); o[0] = first
	return o

## s times the base point, as 32 bytes.
static func _times_base(s: PackedByteArray) -> PackedByteArray:
	var p := [_number(0), _number(1), _number(1), _number(0)]
	var q := [PackedInt64Array(X), PackedInt64Array(Y), _number(1), _mul(PackedInt64Array(X), PackedInt64Array(Y))]
	for i in range(255, -1, -1):                   # the same work for every bit
		if s[i >> 3] >> (i & 7) & 1: p = _add(q, p); q = _add(q, q)
		else: q = _add(p, q); p = _add(p, p)
	var z := _one_over(p[2])
	var out := _bytes(_mul(p[1], z))
	out[31] ^= (_bytes(_mul(p[0], z))[0] & 1) << 7
	return out

## A number of 64 bytes modulo the order of the group.
static func _mod(x: PackedInt64Array) -> PackedByteArray:
	for i in range(63, 31, -1):
		var c := 0
		for j in range(i - 32, i - 12):
			x[j] += c - 16 * x[i] * L[j - (i - 32)]
			c = x[j] + 128 >> 8
			x[j] -= c << 8
		x[i - 12] += c
		x[i] = 0
	var c := 0
	for j in 32:
		x[j] += c - (x[31] >> 4) * L[j]
		c = x[j] >> 8
		x[j] &= 255
	for j in 32: x[j] -= c * L[j]
	var out := PackedByteArray()
	for i in 32:
		x[i + 1] += x[i] >> 8
		out.append(x[i] & 255)
	return out

static func _mod_bytes(b: PackedByteArray) -> PackedByteArray:
	var x := PackedInt64Array(); x.resize(64)
	for i in 64: x[i] = b[i]
	return _mod(x)


static func _secret(seed: PackedByteArray) -> PackedByteArray:
	var d := sha512(seed)
	d[0] &= 248
	d[31] = d[31] & 127 | 64
	return d

## seed: 32 bytes that nobody else knows
static func public_key(seed: PackedByteArray) -> PackedByteArray: return _times_base(_secret(seed).slice(0, 32))

static func sign(seed: PackedByteArray, public: PackedByteArray, message: PackedByteArray) -> PackedByteArray:
	var d := _secret(seed)
	var r := _mod_bytes(sha512(d.slice(32, 64) + message))
	var point := _times_base(r)
	var h := _mod_bytes(sha512(point + public + message))
	var x := PackedInt64Array(); x.resize(64)
	for i in 32: x[i] = r[i]
	for i in 32: for j in 32: x[i + j] += h[i] * d[j]
	return point + _mod(x)
