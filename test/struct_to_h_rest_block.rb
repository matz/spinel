# Struct#to_h with a block yields each member's name and value as two
# values, so a rest parameter gathers what the positional ones leave:
# `|*a|` is [name, value] and `|k, *r|` is [value]. The inline emitter
# bound only the positional parameters, so a rest stayed nil, and a Struct
# read out of a container yielded the pair as one value instead.
R = Struct.new(:version, :platform)
s = R.new('3.2.4', 'macos')
a = []; p s.to_h { |*args| a << args; [args[0], args[1]] }; p a
b = []; p s.to_h { |k, *r| b << [k, r]; [k, r] }; p b
c = []; p s.to_h { |k, v, *r| c << [k, v, r]; [k, v] }; p c
p s.to_h { |*args| args }
p s.to_h { |*args| [args.last, args.first] }
poly = [s, 1].first
d = []; p poly.to_h { |*args| d << args; [args[0], args[1]] }; p d
e = []; p poly.to_h { |k, v| e << [k, v]; [k, v] }; p e
f = []; p poly.to_h { |k, *r| f << [k, r]; [k, r] }; p f
D = Data.define(:x, :y)
dd = D.new(x: 1, y: 2)
g = []; p dd.to_h { |*args| g << args; [args[0], args[1] * 10] }; p g
# What the lone rest gathers follows the receiver: an Array or a Range
# yields each element as one value, a Hash its key and value as two.
def box(x) = [x, 1].first
p box([[:x, 1], [:y, 2]]).to_h { |*args| [args.inspect, args.size] }
p box({ x: 1 }).to_h { |*args| [args.inspect, args.size] }
p box(1..2).to_h { |*args| [args.inspect, args.size] }
p box([1, 2]).to_h { |*args| [args.inspect, args.size] }
p box([[:x, 1]]).to_h { |k, *r| [k, r] }
p box(nil).to_h { |*args| args }
# An Array is read live, element by element, as the block runs; nil's
# to_h is {} with a block too.
xs = [[:a, 1], [:b, 2]]
p box([xs][0]).to_h { |*r| xs[1] = [:c, 3]; r[0] }
p box(nil).to_h { |k, v| [k, v] }
# Optional and post parameters take their share of the two values before
# the rest does.
P2 = Struct.new(:x)
p P2.new(12).to_h { |k, *r, z| [k, [r, z]] }
p P2.new(12).to_h { |k, o = 9, *r| [k, [o, r]] }
p P2.new(12).to_h { |*r, z| [z, r] }
p P2.new(12).to_h { |k, o = 9| [k, o] }
p box(P2.new(12)).to_h { |k, *r, z| [k, [r, z]] }
# A receiver typed only once the whole program is read.
class Holder
  def initialize; @h = {}; end
  def fill(x) = @h = x
  def walk = @h.to_h { |*a| [a.inspect, a.size] }
end
h = Holder.new
h.fill(P2.new(1)); p h.walk
h.fill([[:y, 2]]); p h.walk
