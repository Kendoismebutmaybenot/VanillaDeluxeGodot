class_name FakeVisit
extends NetProviderVisit
## Quick play without a game program: `answer` is what the core would say about the search.

var answer := {}
var asked := []                 # code and rival of every search
var gone := 0


func why_not() -> String: return ""
func now() -> Dictionary: return answer
func poll() -> void: pass
func own_first() -> int: return 1
func own_seats() -> int: return 1


func seek(of := "", rival := false) -> void:
	asked.append([of, rival])
	state = State.WORKING


func leave() -> void:
	if state != State.OFF: gone += 1
	state = State.OFF


## He is in somebody's game.
func inside() -> void:
	state = State.PLAYING
	started.emit()


## The core of a running game: keeps the commands, and gives the answer that a test wants
class Line extends RefCounted:
	var said: Array[String] = []
	var visit := {"role": "off"}
	func net_command(line: String) -> int:
		said.append(line)
		return 0
	func net_status() -> String: return JSON.stringify({"visit": visit})
	func stop() -> void: pass
