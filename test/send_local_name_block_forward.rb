# A forwarder `o.__send__(m, &b)` called with a name read from a local,
# which the compiler takes as one of the Array methods with a block: the
# block's value is a number, so find and detect test it by Ruby's truth
# rules (0 is true), and map! changes the receiver.
def go(o, m, &b) = o.__send__(m, &b)
c = [1, 2]
m = [:map!, :each][0]
p go(c, m) { |x| x * 2 }
p c
f = [:find, :each][0]
p go([0, 5], f) { |x| x * 2 }
p go([1, 2], f) { |x| x > 1 }
p go([1, 2], f) { |x| nil }
d = [:detect, :select][0]
p go([3, 4], d) { |x| x - 3 }
p go([3, 4], [:select, :each][0]) { |x| x - 3 }
p go([3, 4], [:each_slice, :each][1]) { |x| x }
