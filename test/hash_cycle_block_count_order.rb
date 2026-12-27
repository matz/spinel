# cycle with a block evaluates its receiver, then its count, and then walks the Hash, which the count may have changed.
def m(x) = x
h = { a: 1 }
r = []
h.cycle((h[:b] = 2; nil)) { |x| r << x; break if r.size == 5 }
p r
h = { a: 1 }
r = []
h.cycle((h[:b] = 2; m(nil))) { |x| r << x; break if r.size == 5 }
p r
h = { a: 1 }
p(h.cycle((h[:b] = 2; 2)) { |x| p x })
h = { a: 1 }
p(h.cycle((h[:b] = 2; m(2))) { |k, v| p [v, k] })
h = { a: 1 }
h.cycle((h = { c: 3 }; 2)) { |x| p x }
h = { a: 1 }
h.cycle((h = { c: 3 }; m(2))) { |x| p x }
def grow(h) = (h[:z] = 0; 1)
h = { a: 1 }
h.cycle(grow(h)) { |x| p x }
def made = (puts "recv"; { a: 1 })
def cnt = (puts "count"; 2)
made.cycle(cnt) { |x| p x }
(1..2).cycle(cnt) { |x| p x }
q = 1..2
r = []
q.cycle((q = 7..8; m(nil))) { |x| r << x; break if r.size == 3 }
p r
h.cycle(0) { |x| p x }
h.cycle(-1) { |x| p x }
n = 2
h.cycle(n) { |x| p x }
class Holder
  def initialize = @h = { a: 1 }
  def add = (@h[:b] = 2; 1)
  def go = @h.cycle(add) { |x| p x }
end
Holder.new.go
