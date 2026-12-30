# String#scan hands its rows to a block passed on, beside a class with a method of the name
class Bag
  def scan(*r) = [:bag, r]
end
def a(t, *r, &b) = t.scan(*r, &b)
def f(t, r, &b) = t.scan(r, &b)
def g(t, &b) = t.scan(/(l)(.)/, &b)
def h(t, &b) = t.scan(/l./, &b)
def i(t, &b) = t.scan("l", &b)
[Bag.new, "hello lad"].each do |t|
  p a(t, /l/) { |x| p x }, a(t, "l") { |x| p x }, a(t, /(l)(.)/) { |x| p x }, a(t, /(l)(.)/) { |x, y| p [y, x] }
  p f(t, /l/) { |x| p x }, f(t, /(l)(.)/) { |x, y| p [y, x] }
  p g(t) { |x| p x } if Bag === t
  p h(t) { |x| p x }, i(t) { |x| p x }
  p h(t), i(t), a(t, "l"), f(t, /(l)/)
end
