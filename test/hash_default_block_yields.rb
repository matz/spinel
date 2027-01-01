# A Hash's default block that yields to the block of the method that made the Hash.
def memo = Hash.new { |h, k| h[k] = yield(k) }
a = memo { |k| puts "for #{k}"; k * 2 }
b = memo { |k| k.to_s }
p a[2], a[2], b[2], a, b
def plus(n) = Hash.new { |h, k| h[k] = yield(k) + n }
p plus(1) { |k| k * 2 }[2], plus(5) { |k| k * 3 }[2]
def plain = Hash.new { |_, k| yield k }
c = plain { |k| "<#{k}>" }
p c[:x], c.size

class Cache
  def self.build(size) = new(Hash.new { |h, k| h.shift if h.size >= size; h[k] = yield(k) })
  def initialize(h) = @h = h
  def [](k) = @h[k]
  def keys = @h.keys
end
d = Cache.build(2) { |k| [k] }
d[1]; d[2]; d[3]
p d.keys, d[3]

class Memo
  def initialize = @h = Hash.new { |h, k| h[k] = yield k }
  def [](k) = @h[k]
end
class Scaled < Memo
  def initialize(m) = super() { |k| k * m }
end
p Memo.new { |k| k * k }[3], Memo.new { |k| k.to_s * 2 }[4], Scaled.new(3)[4]

def nested = Hash.new { |h, k| h[k] = Hash.new { |g, j| g[j] = yield(k, j) } }
e = nested { |x, y| x * y }
p e[3][4], e
def walked = Hash.new { |h, k| h[k] = [1, 2].map { |x| yield(x + k) } }
p walked { |v| v.to_s }[5]
def maybe = Hash.new { |h, k| h[k] = block_given? ? yield(k) : :none }
p maybe[1], (maybe { |k| k + 1 })[1]
def fib = Hash.new { |h, n| h[n] = n < 2 ? n : yield(h, n) }
p fib { |h, n| h[n - 1] + h[n - 2] }[30]
def none = Hash.new { |_, k| yield k }
begin
  none[1]
rescue LocalJumpError => err
  puts err.message
end

# an at_exit handler, which runs last
def bye = at_exit { puts yield }
bye { "bye" }
bye { 1 }

# one that asks block_given?, alone or beside one that yields
def asked
  a = Hash.new { |h, k| h[k] = yield(k) }
  b = Hash.new { |_, k| block_given? ? k : nil }
  [a[2], b[3]]
end
p asked { |k| k * 10 }
def asks = Hash.new { |_, k| block_given? ? k : nil }
p asks[1], asks { }[2]
ASKS = Hash.new { |_, k| block_given? ? k : -k }
p ASKS[4]
class Asker
  def initialize = @h = Hash.new { |h, k| h[k] = block_given? ? yield(k) : k.to_s }
  def [](k) = @h[k]
end
p Asker.new[1], Asker.new { |k| k + 1 }[1]
def handed(&blk)
  a = Hash.new { |h, k| h[k] = yield(k) }
  b = Hash.new { |_, k| blk ? blk.call(k) : 0 }
  c = Hash.new { |_, k| [1].map { |x| block_given? ? x + k : 0 } }
  [a["x"], b["y"], c[1]]
end
p handed { |k| k.to_s * 2 }
