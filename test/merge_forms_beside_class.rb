# Hash#merge and merge! with nothing, with a splat and with a handed-on block, beside a class with its own
class Bag
  def merge(*r) = [:bag, r]
  def merge!(*r) = [:bag!, r]
  def update(*r) = [:upd, r]
end
def a(t, &b) = t.merge(&b)
def b(t, &b) = t.merge!(&b)
def c(t, &b) = t.update(&b)
def d(t, *a, &b) = t.merge!(*a, &b)
def e(t, *a, &b) = t.update(*a, &b)
def f(t, *a) = t.merge(*a)
def g(t, *a) = t.merge!(*a)
[Bag.new, { a: 1 }].each do |t|
  %i[a b c d e].each { |m| p [m, (send(m, t) { |k, x, y| x + y } rescue [$!.class, $!.message]), (send(m, t) rescue [$!.class, $!.message])] }
  p d(t, { a: 2 }) { |k, x, y| x + y }, d(t, { b: 2 }, { b: 3 }), e(t, { a: 5 }) { |k, x, y| y - x }
  p f(t), f(t, { z: 1 }), g(t), g(t, { z: 1 }, { y: 1 }), t.is_a?(Hash) && t
end
def frozen(h) = h.merge!
begin
  frozen(Bag.new)
  frozen({ a: 1 }.freeze)
rescue FrozenError => e
  puts e.message
end
h = { a: 1 }
p a(h) { 1 }.equal?(h), b(h) { 1 }.equal?(h)
