# nil.method(:fmt), 1.method(:fmt) and an object's capture of a top-level
# def: Object's private method, reached at the end of the receiver's chain,
# called with the arguments the Method's call passes.
def fmt(x) = format("%03d", x)
class K; end
p nil.method(:fmt).call(7), 1.method(:fmt).call(8), "s".method(:fmt).call(9), [1].method(:fmt).call(1)
m = nil.method(:fmt)
p m.arity, m.name, m.receiver, m.owner
p true.method(:fmt).call(2), 1.method(:succ).call
p (nil.method(:nope) rescue $!.class)
p Object.new.method(:fmt).call(3), K.new.method(:fmt).call(4), method(:fmt).call(5)
o = [K.new, 1][ARGV.size]
p o.method(:fmt).call(6)
p [1, 2].map(&3.method(:fmt))
