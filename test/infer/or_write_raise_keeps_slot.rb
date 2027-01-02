# `x ||= raise(...)` writes nothing: a local, an @ivar, an element and an attribute keep the type their other writes give.
class Reg
  def initialize(h, a, n) = (@h = h; @a = a; @n = n)
  attr_accessor :n
  def local_at(v)
    x = v.index(1)
    x ||= raise("no")
    x
  end
  def ivar_at = (@n ||= raise("no"))
  def hash_at(k) = (@h[k] ||= raise("no"))
  def elem_at(i) = (@a[i] ||= raise("no"))
  def attr_at(o) = (o.n ||= raise("no"))
end
r = Reg.new({ 1 => 2 }, [1, 2], ARGV.size)
p r.local_at([1]), r.ivar_at, r.hash_at(1), r.elem_at(1), r.attr_at(r)

# (the program's own raise answers a value, which is written)
class Own
  def raise(m) = m
  def initialize(n) = @n = n
  def own_at = (@n ||= raise("own"))
end
p Own.new(ARGV.size).own_at
