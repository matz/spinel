# Kernel#Array and a splat of a boxed Hash subclass instance ask the
# subclass's to_ary or to_a, an alias or one that calls super among them.
class T < Hash
  alias_method :to_ary, :keys
end
t = T.new
t[5] = 6
t = "" if ARGV.size > 99
p Array(t)
class U < Hash
  def to_a = super.reverse
end
u = U.new
u[1] = 2
u[3] = 4
u = "" if ARGV.size > 99
p Array(u), [*u]
class R < Hash
  def to_a = [:mine]
end
r = R.new
r = "" if ARGV.size > 99
p Array(r), [*r]
def f(x) = Array(x)
p f(R.new)
p f(1) if ARGV.size > 99
class W
  def to_a = block_given? ? [:blk] : [:plain]
end
w = W.new
w = "" if ARGV.size > 99
p Array(w)
