# A Method of a class method captured from a parameter that may hold a
# class or another value, called where the call sits in a block or a for:
# the Method runs the method of what the parameter holds.
class W
  def self.foo = 7
  def self.bar(a, b = 2) = a + b
end
o = Object.new
def o.foo = 8
def nc(k) = k.method(:foo).call
def nb(k, x) = k.method(:bar).call(x)
[W].each { |v| p nc(v) }
for v in [W, o] do p nc(v) end
[W].each { |v| p nb(v, 1) }
p nc(W), nb(W, 5)

class R
  def self.named_captures = nil
end
def nk(k) = k.method(:named_captures).call
[/(?<y>a)/i, R].each { |v| p nk(v) }
