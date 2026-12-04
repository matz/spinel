# String#match and match? with a String pattern and a position to start at:
# the source is compiled as Regexp.new(str) and the match begins at the
# position.

p "abcabc".match("c", 3).begin(0)
p "abcabc".match("c", 3)[0]
p "abcabc".match("z", 1)
p "abcabc".match?("c", 3)
p "abcabc".match?("a", 1)
p "abcabc".match("b.", -3)
s = "x"
p "axbx".match(s, 2).pre_match

def k(t, *a) = t.match(*a)
p k("abcabc", "c", 3).begin(0)
