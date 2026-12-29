# A push, or another store, on the value of a variable's `||=` or `&&=`: the Array it is given is the caller's.
class Keep
  def initialize(a) = @a = a
  def held(v) = (@b ||= @a) << v
  def given(a) = (@c ||= a) << "s"
  def several(a) = (@d ||= a).push("s", :t)
  def ahead(a) = (@e ||= a).unshift(nil)
  def replaced(a)
    @f = [0]
    (@f &&= a) << "s"
  end
  def stored(h) = (@h ||= h)[:k] = "v"
  def b = @b
end
a = [1]
k = Keep.new(a)
k.held(:x)
k.held(:x)
p a, k.b
b, c, d, e = [2], [3], [4], [5]
k.given(b)
k.several(c)
k.ahead(d)
k.replaced(e)
p b, c, d, e
h = { a: 1 }
k.stored(h)
p h

# (what the variable holds already takes the push)
class Started
  def initialize = @b = [0]
  def go(a) = (@b ||= a) << "s"
  def b = @b
end
f = [6]
s = Started.new
s.go(f)
p f, s.b

class Shared
  @@l = nil
  def self.go(a) = (@@l ||= a) << nil
end
g = [7]
Shared.go(g)
p g

def global(a) = ($g ||= a).push("s", :t)
def global_and(a)
  $h = [0]
  ($h &&= a).unshift(1.5)
end
i, j = [8], [9]
global(i)
global_and(j)
p i, j
