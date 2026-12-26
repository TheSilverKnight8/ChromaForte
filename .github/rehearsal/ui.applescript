-- ui.applescript <process id> list | click <button name> | key <character> [command]
on run argv
	set thePid to (item 1 of argv) as integer
	set verb to item 2 of argv
	tell application "System Events"
		set p to first process whose unix id is thePid
		if verb is "list" then
			set out to "front=" & (frontmost of p) & linefeed
			repeat with w in windows of p
				set out to out & "window [" & (name of w) & "] buttons:"
				repeat with b in (every button of w)
					try
						set out to out & " (" & (title of b) & ")"
					end try
				end repeat
				repeat with t in (every static text of w)
					try
						set out to out & linefeed & "    text: " & (value of t)
					end try
				end repeat
				set out to out & linefeed
			end repeat
			return out
		else if verb is "click" then
			repeat with w in windows of p
				repeat with b in (every button of w)
					try
						if (title of b) is (item 3 of argv) then
							click b
							return "clicked"
						end if
					end try
				end repeat
			end repeat
			return "no such button"
		else if verb is "where" then
			repeat with w in windows of p
				repeat with b in (every button of w)
					try
						if (title of b) is (item 3 of argv) then
							set {x, y} to position of b
							set {ww, hh} to size of b
							return "c:" & ((x + ww / 2) as integer) & "," & ((y + hh / 2) as integer)
						end if
					end try
				end repeat
			end repeat
			return "none"
		else if verb is "menu" then
			set out to ""
			repeat with m in menu items of menu 1 of menu bar item 2 of menu bar 1 of p
				set out to out & (name of m) & linefeed
			end repeat
			return out
		else if verb is "front" then
			set frontmost of p to true
			return "front"
		else if verb is "command" then
			keystroke (item 3 of argv) using command down
			return "pressed"
		else if verb is "code" then
			key code ((item 3 of argv) as integer)
			return "pressed"
		else if verb is "choose" then
			click (first menu item of menu 1 of menu bar item 2 of menu bar 1 of p whose name starts with (item 3 of argv))
			return "chosen"
		end if
	end tell
end run
