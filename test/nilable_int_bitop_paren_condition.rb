# & | ^ on an Integer that may be nil as the last statement of parentheses
# that run others first, used as a test: only its truth is asked.
def pick(s, ch) = s.index(ch)
x = pick("abc", "z")
puts((x = (x if ARGV.empty?); x & 1) ? "t" : "f")
puts((x = (x if ARGV.empty?); x | 1) ? "t" : "f")
puts((x = (x if ARGV.empty?); x ^ nil) ? "t" : "f")
y = pick("abc", "b")
puts((z = 2; y & z) ? "t" : "f")
puts "ran" if (puts("first"); (x & 1))
puts "ran2" if (puts("second"); (x | 3))
