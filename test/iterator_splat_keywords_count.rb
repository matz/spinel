# An Array's iterator that takes no argument counts the keywords behind a splat: CRuby's ArgumentError, and the block is not run

class U
  include Enumerable
  def initialize(m) = @m = m
  def each(*args, **kwargs, &block) = @m.each(*args, **kwargs, &block)
  def each_slice(*a, **k, &b) = @m.each_slice(*a, **k, &b)
  def select(*a, **k, &b) = @m.select(*a, **k, &b)
  def each_with_index(*a, **k, &b) = @m.each_with_index(*a, **k, &b)
  def index(*a, **k, &b) = @m.index(*a, **k, &b)
end
def try = yield
def err
  yield
rescue ArgumentError => e
  puts e.message
end
u = U.new([3, 4, 5])
u.each { |m| puts m }
p u.map { |x| x * 2 }
p u.each.class
u.each_slice(2) { |x| p x }
p u.select { |x| x > 3 }, u.index { |x| x == 4 }, u.index(5)
u.each_with_index { |x, i| p [x, i] }
p u.sort_by { |x| -x }
u.each { |m| next if m == 3; puts m; break }
err { u.each(1) { |m| puts m } }
err { u.each(k: 1) { |m| puts m } }
err { u.each(k: 1) }
err { u.select(1) { |m| m } }
err { u.each_slice { |m| m } }
