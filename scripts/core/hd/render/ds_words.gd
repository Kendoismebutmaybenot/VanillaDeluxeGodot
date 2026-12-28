class_name DsWords
## Reads what is written in a picture of the DS game. Its letters are always the same dots, so a line can be found again exactly and be drawn
## with the letters of the chosen style, in any size, and in the language of the menus.

const INK := 235                # the letters are white, their shadow is grey
const SPACE := 5                # so many empty dots between two letters are a space

static var _shapes := []        # [how many dots, letter, its columns as bits, first column], the fullest first


## Lines of a picture: [{text, box: Rect2i from its first to its last dot, and as high as a capital letter}]. Empty when something in it is no letter of the font: then the picture stays.
static func read(img: Image) -> Array:
	var font := NitroFont.shared()
	if font == null: return []
	if _shapes.is_empty(): _learn(font)
	var size := img.get_size()
	var ink := []                                  # for each row of dots: x -> true
	for y in size.y:
		var row := {}
		for x in size.x:
			var c := img.get_pixel(x, y)
			if c.a > 0.5 and maxi(c.r8, maxi(c.g8, c.b8)) >= INK: row[x] = true      # a number in it can be yellow
		ink.append(row)
	var out := []
	var y := 0
	while y < size.y:
		if ink[y].is_empty():
			y += 1
			continue
		var best := {}
		for top in range(maxi(y - font._ch + 1, -font._ch + 1), y + 1):      # the first ink can belong to a low letter
			var line := _line(ink, top, font._ch, size.x)
			if line.size() and (best.is_empty() or line.dots > best.dots): best = line
		if best.is_empty(): return []
		out.append({"text": best.text, "box": best.box})
		y = best.low + 1
		while y < size.y and y < best.top + font._ch and _empty_from(ink, y, best.top + font._ch): break
	return out


static func _empty_from(ink: Array, from: int, to: int) -> bool:
	for y in range(from, mini(to, ink.size())): if not ink[y].is_empty(): return false
	return true


static func _learn(font: NitroFont) -> void:
	for code: int in font._map:
		if code <= 32 or code > 0xff: continue
		var g: int = font._map[code]
		var columns := []; var dots := 0
		for x in font._cw:
			var bits := 0
			for y in font._ch:
				if font.dot(g, x, y): bits |= 1 << y; dots += 1
			columns.append(bits)
		while columns.size() and columns[-1] == 0: columns.remove_at(columns.size() - 1)
		var first := 0
		while first < columns.size() and columns[first] == 0: first += 1
		if first < columns.size(): _shapes.append([dots, char(code), columns.slice(first), first])
	_shapes.sort_custom(func(a: Array, b: Array) -> bool: return a[0] > b[0])


## One line whose cells begin in row `top`. {} when not every dot of it belongs to a letter
static func _line(ink: Array, top: int, high: int, wide: int) -> Dictionary:
	var columns := PackedInt32Array(); columns.resize(wide)
	var all := 0; var low := -1
	for r in high:
		var y := top + r
		if y < 0 or y >= ink.size(): continue
		for x: int in ink[y]:
			columns[x] |= 1 << r
			all += 1
			low = maxi(low, y)
	if all == 0: return {}
	var text := ""; var x := 0; var first := -1; var end := 0
	while x < wide:
		if columns[x] == 0:
			x += 1
			continue
		var found: Array = []
		for s: Array in _shapes:
			var c: Array = s[2]
			if x + c.size() > wide: continue
			var fits := true
			for i in c.size():
				if columns[x + i] != c[i]:
					fits = false
					break
			if fits and (x + c.size() >= wide or columns[x + c.size()] == 0 or s[0] > 3):
				found = s
				break
		if found.is_empty(): return {}
		if first < 0: first = x
		elif x - end >= SPACE: text += " "
		text += found[1]
		x += found[2].size()
		end = x
	return {"text": text, "dots": all, "top": top, "low": low, "box": Rect2i(first, top + 2, end - first, 11)}
