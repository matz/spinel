# .new on a parenthesized sequence ending in a local that may be nil: the
# object read back out of an Array literal beside an Integer or a String
# is the object.
class Point; end
x = (k = Point; k = nil if ARGV.size > 99; k).new
p x.class
w = [x, 1]
p w[0].class
v = [x, 1][0]
p v.class
y = (ARGV.size > 99 ? nil : Point).new
p [y, 1][0].class
p [x, "a"][0].class
x = (k = Point; k = nil if ARGV.size > 99; k)
p [x, 1][0]
y = [(j = Point.new; j = nil if ARGV.size > 99; j), 2][0]
p y.class
def id(o) = o
z = id((q = Point.new; q = nil if ARGV.size > 99; q))
p [z, 1][0].class
