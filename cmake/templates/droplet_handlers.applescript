-- SPDX-License-Identifier: MIT

-- The handlers that the droplet scripts share. CMake appends this file to a droplet's script (xsflib_add_droplet).
-- tests/cmake/droplet_report_test.applescript tests them, but for showResults.

-- Shows the results of a run in a dialog with the title appTitle. results is {report text, output folders}. With output
-- folders, the dialog offers to open them.
on showResults(results, appTitle)
	set {reportText, folders} to results
	if (count of folders) is 0 then
		display dialog reportText buttons {"OK"} default button 1 with title appTitle with icon caution
	else
		if (count of folders) is 1 then
			set openLabel to "Open Folder"
		else
			set openLabel to "Open Folders"
		end if
		set answer to display dialog reportText buttons {"OK", openLabel} default button 2 with title appTitle
		if button returned of answer is openLabel then
			repeat with d in folders
				do shell script "open " & quoted form of (d as text)
			end repeat
		end if
	end if
end showResults

-- Returns the name of the file or folder at the POSIX path p.
on lastPathComponent(p)
	-- A folder's POSIX path ends in a slash. The tools name the folder without it.
	if p ends with "/" and (length of p) > 1 then set p to text 1 thru -2 of p
	set saved to AppleScript's text item delimiters
	set AppleScript's text item delimiters to "/"
	set parts to text items of p
	set AppleScript's text item delimiters to saved
	return item -1 of parts
end lastPathComponent

-- Returns the last line of t that isn't empty, or t when every line is empty.
on lastLine(t)
	set theLines to paragraphs of t
	repeat with i from (count of theLines) to 1 by -1
		if (item i of theLines) is not "" then return item i of theLines
	end repeat
	return t
end lastLine

-- Returns the items of theList as text, one line for each item.
on joinLines(theList)
	set saved to AppleScript's text item delimiters
	set AppleScript's text item delimiters to return
	set joined to theList as text
	set AppleScript's text item delimiters to saved
	return joined
end joinLines

-- Returns the report of a run of a rip or play tool: {report text, output folders}, with one report line per input, up
-- to 20 lines. output is what the tool printed, stdout and stderr together, and fileNames the names of its inputs.
on reportOfRun(output, fileNames)
	-- With more than one input, the tool starts the messages about each one with a line that holds the input's name
	-- and a colon. With one, or when it stops before the inputs, all its messages go together.
	set theLines to paragraphs of output
	set sectionStarts to {}
	set sectionNames to {}
	repeat with k from 1 to count of theLines
		set ln to item k of theLines
		if (length of ln) > 1 and ln ends with ":" then
			if fileNames contains (text 1 thru -2 of ln) then
				set end of sectionStarts to k
				set end of sectionNames to text 1 thru -2 of ln
			end if
		end if
	end repeat
	if (count of sectionStarts) is 0 then
		set sectionStarts to {0}
		set sectionNames to {""}
	end if

	set report to {}
	set folders to {}
	repeat with j from 1 to count of sectionStarts
		set firstIndex to (item j of sectionStarts) + 1
		set lastIndex to count of theLines
		if j < (count of sectionStarts) then set lastIndex to (item (j + 1) of sectionStarts) - 1
		set fileName to item j of sectionNames

		-- The last line says what the tool did with the input. If the tool wrote something, the line before
		-- "output:" says it instead. A line starting with "error" means the input failed.
		set sectionText to ""
		if lastIndex is not less than firstIndex then
			set sectionText to joinLines(items firstIndex thru lastIndex of theLines)
		end if
		set summary to lastLine(sectionText)
		set failed to false
		repeat with k from firstIndex to lastIndex
			set ln to item k of theLines
			if ln starts with "error" then set failed to true
			if ln starts with "output: " then
				if k > firstIndex then set summary to item (k - 1) of theLines
				set outFolder to folderOf(text 9 thru -1 of ln)
				if folders does not contain outFolder then set end of folders to outFolder
			end if
		end repeat

		if failed then
			set summary to errorMessage(sectionText)
			if fileName is not "" and summary does not contain fileName then set summary to fileName & ": " & summary
		end if
		set end of report to summary
	end repeat
	if (count of report) > 20 then
		set shown to items 1 thru 20 of report
		set end of shown to "and " & ((count of report) - 20) & " more"
		set report to shown
	end if
	return {joinLines(report), folders}
end reportOfRun

-- Returns the path itself for a folder, or else the folder the file is in.
on folderOf(p)
	try
		do shell script "test -d " & quoted form of p
		return p
	on error
		return do shell script "dirname " & quoted form of p
	end try
end folderOf

-- Returns the last error message and its indented continuation lines, or the last output line if no error was found.
on errorMessage(t)
	set theLines to paragraphs of t
	set startIndex to 0
	repeat with i from 1 to count of theLines
		if item i of theLines starts with "error" then set startIndex to i
	end repeat
	if startIndex is 0 then return lastLine(t)

	set whole to item startIndex of theLines
	repeat with i from startIndex + 1 to count of theLines
		set ln to item i of theLines
		if ln does not start with " " then exit repeat
		set whole to whole & " " & trimmed(ln)
	end repeat
	return whole
end errorMessage

on trimmed(s)
	repeat while s starts with " "
		if (length of s) is 1 then return ""
		set s to text 2 thru -1 of s
	end repeat
	return s
end trimmed
