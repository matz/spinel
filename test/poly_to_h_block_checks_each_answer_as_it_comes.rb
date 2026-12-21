# to_h with a block on a value of more than one type: the block runs on
# each element (a Hash's and a Struct's key and value as two values),
# each answer is checked as it comes, and a failure names the index only
# for an Array; captures, ivars, next, break, return and yield as a block
S = Struct.new(:x, :y)
class Pt; def initialize(a) = @a = a; def to_ary = [@a, @a * 2]; end
xs = [{a: 1, b: 2}, S.new(3, 4), [5, 6], (1..2), nil, [7].each]
xs.each do |x|
  p x.to_h { |k| [k, 1] } rescue p $!
  p x.to_h { |k, v| [v, k] } rescue p $!
  p x.to_h { |*r| [r.size, r] } rescue p $!
  p x.to_h { |e| Pt.new(1) } rescue p $!
  p x.to_h { 5 } rescue p $!
  p x.to_h { [1] } rescue p $!
end
y = 3
y = [1] if ARGV.size > 9
p((y.to_h { |e| [e, e] } rescue $!))

x = {a: 1, b: 2}
x = 1 if ARGV.size > 9
begin; x.to_h { |k, v| puts k; 5 }; rescue TypeError => e; p e.message; end
n = 0
h = x.to_h { |k, v| n += v; next [k, 0] if v == 2; [k, n] }
p h, n
p(x.to_h { |k, v| break :early if v == 2; [k, v] })

class K2
  def initialize(x) = (@x = x; @t = 0)
  def go = @x.to_h { |k, v| @t += v; [k, @t] }
  def ret = (@x.to_h { |k, v| return :out if v == 2; [k, v] }; :no)
  def yl = @x.to_h { |k, v| [k, yield(v)] }
  attr_reader :t
end
k = K2.new(x)
p k.go, k.t, k.ret, k.yl { |v| v * 3 }
z = [[:p, 1]]
z = {q: 2} if ARGV.size > 9
p K2.new(z).go
