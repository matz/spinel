# A Hash subclass's own to_a or to_ary answers Kernel#Array and a splat of its
# instance held boxed
class R < Hash
  def to_a = [:mine]
end
r = R.new
r = "" if ARGV.size > 99
p Array(r)
p [*r]
class Q < Hash
  def to_ary = [:mine]
end
q = Q.new
q = "" if ARGV.size > 99
p Array(q)
def f(x) = Array(x)
p f(R.new)
f(1) if ARGV.size > 99
h = { a: 1 }
h = "" if ARGV.size > 99
p Array(h)
