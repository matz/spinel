# A value a send of a name the run gives answers is one of its arms' values:
# a store through it widens the Array a Struct member holds.
Box = Struct.new(:a)
def add(out) = out << "z"
src = [1, 2]
x = Box.new(src).__send__((ARGV.empty? ? :a : :itself))
add(x)
p src, x
y = Box.new([3]).__send__((ARGV.empty? ? :a : :to_a)).itself
add(y)
p y
