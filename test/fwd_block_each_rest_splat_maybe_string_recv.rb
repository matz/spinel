# A method handing a rest parameter and its &block on to each of a receiver
# that may hold another kind (a String here) walks the receiver at a call
# with a block, and answers the receiver.
def walk(t, *a, &b) = t.each(*a, &b)
walk("x") if ARGV.size > 99
walk([1, 2]) { |x| p x }
p(walk([3]) { |x| x })
walk({a: 1}) { |k, v| p k }
p(walk([4, 5]).to_a)

def walk_nil(t, *a, &b) = t.each(*a, &b)
walk_nil(nil) if ARGV.size > 99
walk_nil(1..2) { |x| p x }
