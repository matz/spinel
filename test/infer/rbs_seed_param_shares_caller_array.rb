# A parameter --rbs declares untyped or Array[untyped] (as --emit-rbs writes
# it) holds the caller's own Array: what the method stores through it widens
# the caller's Array, as it does with no signature. Read back, the call
# copied the caller's Array into the parameter, and the push raised
# TypeError or was refused for reaching only the copy.
def app(o) = o << "!"
p app([1, 2])
p app(+"ok")

def put(h, k) = h[k] = "v"
h = {"a" => 1}
put(h, "b")
put([0], 0)
p h

def add(list, x)
  list << x
end
nums = [1, 2]
add nums, "three"
p nums

def setter(a, i) = a[i] = "s"
xs = [1, 2, 3]
setter(xs, 1)
setter([1.0], 0)
p xs

class Box
  def initialize = @items = [1.5]
  def items = @items
  def fill(x) = add(@items, x)
end
b = Box.new
b.fill(:sym)
p b.items
