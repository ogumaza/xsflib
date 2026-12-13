-- SPDX-License-Identifier: MIT

-- Checks the report of the droplet of a rip or play tool (reportOfRun in droplet_handlers.applescript) against the
-- lines of docs/command-line.md: the line of each input when there are several, the last line of a rip, the line
-- before "output:", and an error with its indented continuation. droplet_report_test.cmake appends the handlers and
-- runs the script with osascript, with an existing folder as its argument. The script shows no window.

on run argv
	set outFolder to item 1 of argv
	set failures to {}

	-- Two inputs: a rip that wrote minis, then one that failed. The error names the input already.
	set output to joinLines({"game.xyz:", "wrote " & outFolder & "/game.xyzlib", ¬
		"game.xyz: 12 minixyz files; 3 sounds skipped (2 data missing, 1 no sound)", "output: " & outFolder, ¬
		"other.xyz:", "error: other.xyz: not a game or a sound archive"})
	set {reportText, folders} to reportOfRun(output, {"game.xyz", "other.xyz"})
	set expected to joinLines({"game.xyz: 12 minixyz files; 3 sounds skipped (2 data missing, 1 no sound)", ¬
		"error: other.xyz: not a game or a sound archive"})
	if reportText is not expected then set end of failures to "two inputs: " & reportText
	if folders is not {outFolder} then set end of failures to "two inputs: the folders"

	-- A rip with nothing to rip: its last line, and no folder.
	set {reportText, folders} to reportOfRun("game.xyz: nothing to rip; 1 sound skipped (no sound)", {"game.xyz"})
	if reportText is not "game.xyz: nothing to rip; 1 sound skipped (no sound)" then ¬
		set end of failures to "nothing to rip: " & reportText
	if folders is not {} then set end of failures to "nothing to rip: a folder"

	-- One render: the line before "output:", and the folder of the file.
	set output to joinLines({"song.wav: 1.00 s rendered in 0.01 s (100.00x real time) after 0.00 s of boot", ¬
		"output: " & outFolder & "/song.wav"})
	set {reportText, folders} to reportOfRun(output, {"song.minixyz"})
	if reportText is not "song.wav: 1.00 s rendered in 0.01 s (100.00x real time) after 0.00 s of boot" then ¬
		set end of failures to "a render: " & reportText
	if folders is not {outFolder} then set end of failures to "a render: the folder"

	-- A bad command line, with one input: the error and its continuation.
	set output to joinLines({"error: --mode must be game or archive", "  (game mode runs the game's code)"})
	set {reportText, folders} to reportOfRun(output, {"game.xyz"})
	if reportText is not "error: --mode must be game or archive (game mode runs the game's code)" then ¬
		set end of failures to "a bad command line: " & reportText

	-- The other handlers.
	if lastPathComponent("/a/b/game.xyz") is not "game.xyz" then set end of failures to "lastPathComponent of a file"
	if lastPathComponent("/a/b/") is not "b" then set end of failures to "lastPathComponent of a folder"
	if lastLine(joinLines({"one", "two", "", ""})) is not "two" then set end of failures to "lastLine"

	if (count of failures) > 0 then error joinLines(failures) number 1
	return "droplet report tests passed"
end run
