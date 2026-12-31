# String#split with no argument runs its block and answers the String, beside a class with its own split
class Bag
  def split(*r) = [:bag, r]
end
def f(t, &b) = t.split(&b)
def k(t)
  n = 0; seen = []
  r = t.split { |x| n += x.size; seen << x; next if n > 2; n += 1 }
  [n, seen, r]
end
def m(t) = t.split { |x| break x if x == "bb" }
n = 0
[Bag.new, "a bb ccc", " "].each { |t| p f(t) { |x| n += x.size }, k(t), m(t) }
p n
def a(t, *r, &b) = t.split(*r, &b)
def f2(t, &b) = t.split(&b)
def g(t, &b) = t.split("b", &b)
def h(t) = t.split(/ /) { |x| p x }
def i(t) = t.split(",", 2) { |x| p x }
[Bag.new, "a b,c d"].each do |t|
  p a(t) { |x| p x }, a(t, "b") { |x| p x }, a(t, /b/, 2) { |x| p x }, a(t), a(t, ",")
  p f2(t) { |x| p x }, f2(t), g(t) { |x| p x }, g(t), h(t), i(t)
end
