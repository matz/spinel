# format and String#% with a numbered width or precision (*N$).
p format("%1$*2$s|", "ab", 6)
p format("%1$.*2$f", 3.14159, 2)
p "%2$*1$d|" % [5, 42]
p format("%2$-*1$s|", 4, "x")
p format("%1$*3$.*2$f|", 2.5, 3, 9)
["%*.*2$s","%1$*s|","%1$*2$.*s","%*2$.*2$s","%2$*1$s","%*2$s","%*s|","%-*s|"].each{|f| begin; p [f, format(f, 5, 5, 5)]; rescue => e; p [f, e.message]; end }
