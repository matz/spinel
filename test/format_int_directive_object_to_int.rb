# An integer directive of format, sprintf and String#% converts a program
# object through its #to_int, then #to_i, as CRuby's does.
class Bar; def to_int = 2; end
class Baz; def to_i = 7; end
class Qux; def to_int = 3; def to_i = 9; end
p "%d" % Bar.new
v = Bar.new
p format("%d", v), format("%x", v), format("%05d|%s", Qux.new, 1)
p(begin; format("%d", Baz.new); rescue TypeError => e; e.message; end)
p(begin; format("%d", Object.new); rescue TypeError => e; e.message; end)
w = [Bar.new, 1].first
p format("%d", w)
