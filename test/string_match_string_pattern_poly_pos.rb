# String#match and match? with a String pattern and a position held in a
# value of more than one type.

pos = [3, "x"][0]
p "abcabc".match("c", pos).begin(0)
p "abcabc".match?("c", pos)
p "abcabc".match?("a", pos)
p "abcabc".match("c", [3, 2.5][0]).begin(0)

def at(s, pos) = s.match("c", pos)
at("x", "y") if ARGV.size > 99
p at("abcabc", 3).begin(0)

def at?(s, pos) = s.match?("c", pos)
at?("x", "y") if ARGV.size > 99
p at?("abcabc", 3)
p at?("abcabc", 6)
