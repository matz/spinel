# A module extended onto a Hash or an Array literal: its methods, its constants, super into the builtin, and
# an object of the same class beside it that is not extended.
module Outer
  LIMIT = 10
  module Tools
    SCALE = 3
    def total = values.sum * SCALE
    def capped(extra = 1, *more, key: 0) = [total + extra + more.sum + key, LIMIT].min
    def size = super + 100
    def me = self
    def both = [size, total]
    def with_block(x) = yield(x, size)
    def fetch(k, d = nil) = super(k, "none")
  end
end
def show(h)
  p h.total, h.capped, h.capped(1, 2, key: 5), h.size, h.length
  p h.both
  p h.fetch(:zz), h.me.size
  h.with_block(3) { |a, b| p [a, b] }
  p h.is_a?(Outer::Tools), h.is_a?(Hash), Outer::Tools === h
end
h = { a: 1, b: 2 }
puts h.size
h.extend(Outer::Tools)
show(h)
plain = { a: 1 }
begin
  show(plain)
rescue NoMethodError => e
  puts e.message
end
d = h.dup
p d.size, h.size
p h
h[:c] = 5
p h.total
[true, false].each do |on|
  a = [1, 2]
  a.extend(Outer::Tools) if on
  p a.size, a.length, a.first
end
