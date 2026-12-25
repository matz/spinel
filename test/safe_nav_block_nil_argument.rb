# A block call by `&.` on a parameter that is only ever nil answers nil, and is
# handed on as nil to a parameter or an initializer that takes another kind.
class Box
  def initialize(v) = @v = v
  def v = @v
end
Box.new("emi") if ARGV.size > 99
def show(v) = v
show("a")
show(:b) if ARGV.size > 99
def lent(n) = n
lent(5)
def a(v) = lent(v&.map { |x| x })
def b(v) = lent(v&.each { |x| p x })
def d(v) = lent(v&.sum { |x| x })
def e(v) = lent(v&.inject(0) { |s, x| s + x })
def f(v) = Box.new(v&.collect { |x| x }).v
def g(v) = Box.new(v&.map(&:to_s)).v
def h(v)
  r = v&.each_with_index { |x, i| p x }
  r.nil?
end
def i(v) = v&.map { |x| break 3 }
def j(v) = v&.then { |x| x }
def k(v)
  v&.map { |x| return 9 }
  "end"
end
def l(v) = (v&.map { |x| x } || [1]).size
p a(nil), b(nil), d(nil), e(nil), f(nil), g(nil), h(nil), i(nil), j(nil), k(nil), l(nil)
