# A local written from itself many times beside a user <<: the alias walk
# expands each write once per query, so the compile stays fast.
class Acc
  def initialize = @n = 0
  def <<(v) = (@n += v; self)
  attr_reader :n
end
def f(a, t)
  x = a
  x = x if t
  x = x if t
  x = x if t
  x = x if t
  x = x if t
  x = x if t
  x = x if t
  x = x if t
  x = x if t
  x = x if t
  x = x if t
  x = x if t
  x = x if t
  x = x if t
  x = x if t
  x = x if t
  x = x if t
  x = x if t
  x = x if t
  x = x if t
  x = x if t
  x = x if t
  x = x if t
  x = x if t
  x = x if t
  x = x if t
  x = x if t
  x = x if t
  x = x if t
  x = x if t
  x = x if t
  x = x if t
  x = x if t
  x = x if t
  x = x if t
  x = x if t
  x = x if t
  x = x if t
  x = x if t
  x = x if t
  x = x if t
  x = x if t
  x = x if t
  x = x if t
  x = x if t
  x = x if t
  x = x if t
  x = x if t
  x = x if t
  x = x if t
  x = x if t
  x = x if t
  x = x if t
  x = x if t
  x = x if t
  x = x if t
  x = x if t
  x = x if t
  x = x if t
  x = x if t
  x << 1
  x
end
def g(t)
  y = []
  y = y if t
  y = y if t
  y = y if t
  y = y if t
  y = y if t
  y = y if t
  y = y if t
  y = y if t
  y = y if t
  y = y if t
  y = y if t
  y = y if t
  y = y if t
  y = y if t
  y = y if t
  y = y if t
  y = y if t
  y = y if t
  y = y if t
  y = y if t
  y = y if t
  y = y if t
  y = y if t
  y = y if t
  y = y if t
  y = y if t
  y = y if t
  y = y if t
  y = y if t
  y = y if t
  y = y if t
  y = y if t
  y = y if t
  y = y if t
  y = y if t
  y = y if t
  y = y if t
  y = y if t
  y = y if t
  y = y if t
  y = y if t
  y = y if t
  y = y if t
  y = y if t
  y = y if t
  y = y if t
  y = y if t
  y = y if t
  y = y if t
  y = y if t
  y = y if t
  y = y if t
  y = y if t
  y = y if t
  y = y if t
  y = y if t
  y = y if t
  y = y if t
  y = y if t
  y = y if t
  y << "s"
  y
end
p f(Acc.new, true).n, g(true)
