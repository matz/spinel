# format and String#% with a numbered width or precision (*N$).
p format("%1$*2$s|", "ab", 6)
p format("%1$.*2$f", 3.14159, 2)
p "%2$*1$d|" % [5, 42]
p format("%2$-*1$s|", 4, "x")
p format("%1$*3$.*2$f|", 2.5, 3, 9)
