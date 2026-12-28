class_name GameWords
## The messages of the DS game in the language of the menus, for the styles that write them with letters of their own. The USA version only has
## them in English. A message is found by its words: %d stands for the number in it.

const ES := {
	"Yes": "Sí", "No": "No", "Continue": "Continuar", "Save": "Guardar", "Options": "Opciones", "Quit": "Salir", "Return to map": "Volver al mapa",
	"You need %d Star Coins to go through here. Do you want to spend the Star Coins?": "Necesitas %d Monedas Estrella\npara pasar por aquí.\n¿Quieres gastarlas?",
	"Save?": "¿Guardar?",
	"Unsaved data will be lost. Do you want to quit?": "Se perderá lo que no se guardó.\n¿Quieres salir?",
	"All your current data will be lost. Are you sure?": "Se perderán todos tus datos.\n¿Seguro?",
	"You don't have enough Star Coins! You need %d Star Coins to go through here.": "¡No tienes suficientes Monedas\nEstrella! Necesitas %d para\npasar por aquí.",
	"Saving...": "Guardando...", "Saved.": "Guardado.",
	"Welcome to the secret Challenge mode. Think you can reach the goal? If you get stuck, press START and choose Return to Map.": "Este es el modo Desafío secreto.\n¿Crees que llegarás a la meta?\nSi no puedes seguir, pulsa START\ny elige Volver al mapa.",
	"You can't save here. Do you want to quit?": "Aquí no se puede guardar.\n¿Quieres salir?",
	"Are you sure?": "¿Seguro?",
	"Do you want to spend %d Star Coins?": "¿Quieres gastar\n%d Monedas Estrella?",
	"You don't have enough Star Coins! You need %d Star Coins.": "¡No tienes suficientes Monedas\nEstrella! Necesitas %d.",
	"If you get stuck, press START and choose Return to Map.": "Si no puedes seguir, pulsa START\ny elige Volver al mapa.",
}


## lines: of DsWords.read. The same list in the other language. Lines that belong to no known message stay as they are.
static func said(lines: Array) -> Array:
	if UiText.language != "es": return lines
	var out := []
	var i := 0
	while i < lines.size():
		var words := ""; var found := ""; var count := 0; var number := 0
		var first := i
		for j in range(i, lines.size()):                 # the longest message that begins here
			words += (" " if words != "" else "") + str(lines[j].text)
			var n := _number(words)
			var key := words if n < 0 else words.replace(str(n), "%d")
			if ES.has(key): found = key; count = j - i + 1; number = n
		if found == "":
			out.append(lines[i])
			i += 1
			continue
		var box: Rect2i = lines[first].box
		for j in range(first, first + count): box = box.merge(lines[j].box)
		var fresh: PackedStringArray = (ES[found] % number if "%d" in found else ES[found]).split("\n")
		var step := 19
		for j in fresh.size():
			out.append({"text": fresh[j], "box": Rect2i(box.position.x, box.get_center().y - 6 + roundi((j - (fresh.size() - 1) / 2.0) * step), box.size.x, 12)})
		i += count
	return out


static func _number(s: String) -> int:
	var digits := ""
	for c in s:
		if c in "0123456789": digits += c
		elif digits != "": break
	return int(digits) if digits != "" else -1
