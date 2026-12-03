# A method that forwards its block through __send__ with a runtime name,
# called with a block that answers nil at one site and a value at another:
# each site's block answers its own value.
def go(o, m, &b) = o.__send__(m, &b)

a = [7, 8]
go(a, :each) { |x| p x }
p(go(a, :each) { |x| break x * 2 if x > 7 })
go(a, :map) { |x| p x }
p(go(a, :map) { |x| nil if x > 9 })
p(go(a, :map) { |x| break x * 2 if x > 9 })
r = go(a, :map) { |x| nil }
p r
p(go(a, :map) { |x| x + 1 })
p(go(a, :each) { |x| break if x > 7 })
p(go(a, :select) { |x| x > 7 })
p(go(a, :map) { |x| x > 7 ? "s" : nil })

class W
  def initialize(o) = @o = o
  def method_missing(m, *a, &b) = @o.__send__(m, *a, &b)
end

w = W.new([7, 8])
w.each { |x| p x }
p(w.each { |x| break x * 2 if x > 7 })
w.map { |x| p x }
p(w.map { |x| nil if x > 9 })
p(w.map { |x| x * 3 })
