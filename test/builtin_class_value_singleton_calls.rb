# Class methods of builtin classes called through a value that holds the
# class: a method the identity function hands back, a local that may also
# be nil, a block parameter over a list of classes. Each answers as the
# call on the constant does.

def id(v) = v
def y(v) = yield(v)

y("s") { |v| v } if ARGV.size > 99
p y(File) { |v| v }.delete

k = Enumerator
k = nil if ARGV.size > 99
p k.produce([0, 1]) { |a, b| [b, a + b] }.take(5)

class Plain; end
p [Array, Hash, Regexp].map { |c| c.try_convert(Plain.new) { } }
p [Array, Hash].map { |c| c.try_convert(c == Array ? [1] : { a: 1 }) }

f = [3].map { |w| id(Fiber).new { 5 } }
p f[0].resume
h = id(Fiber).new { |x| Fiber.yield(x + 1); :done }
p h.resume(4), h.resume

r = Range
r = nil if ARGV.size > 99
rg = r.new([[9, 9], 1].first, [[1, 2, 3], 1].first)
p rg, rg.cover?([5, 5]), rg.cover?([9, 9, 1])
p((r.new([1], {}) rescue $!.message))

g = Fiber.new do
  Fiber[:n] = 1
  Fiber.yield
  fk = Fiber
  fk = nil if ARGV.size > 99
  p fk[:n]
end
g.resume
g.resume
