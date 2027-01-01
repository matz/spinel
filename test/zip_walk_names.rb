# the names a zip walk's block takes, beside the program's own; and a walk whose Arrays turn out to hold objects
def t
  p yield
rescue Exception => e
  puts "#{e.class}: #{e.message}"
end

def kept
  x = 50
  y = 60
  s = [1, 2].zip([3, 4]).sum { |x, y| x * y }
  [s, x, y]
end
t { kept }
x = 50
y = 60
def z1 = [1, 2].zip([3, 4]).sum { |x, y| x * y }
t { z1 }
p x, y
def m(a, b, x) = a.zip(b).sum { |x, y| x + y } + x
t { m([1], [2], 10) }
def z2 = [1, 2].zip([3, 4]).map { |x, y| z = x if x > 1; z }
t { z2 }
def z3 = [1, 2].zip([3, 4]).map { |x, y| x = x * 2; y = x + y; y }
t { z3 }
def z4 = [1, 2].zip([3, 4]).map { |x, y| [[5, 6].zip([7, 8]).sum { |x, y| x * y }, 1] }
t { z4 }
a = [1, 2, 3]
t { a.zip(a).sum { |x, y| x * y } }
t { a = a.zip(a).map { |x, y| x * y }; a }
t { 3.times.map { |k| a.zip([k, k, k]).sum { |x, y| x * y + k } } }
class Evil
  def initialize(a) = @a = a
  def +(o)
    @a.clear
    7
  end
end
def add(a, v) = a << v
def add2(a, v) = add(a, v)
def walk(a, b) = a.zip(b).sum { |x, y| x + (y || 1000) }
t { walk([1, 2], [3, 4]) }
w = [3, 4, 5]
u = [1]
u.pop
add2(u, Evil.new(w))
add2(u, 2)
add2(u, 3)
t { walk(u, w) }
p w
def both(a, b)
  n = 0
  a.zip(b).map { |x, y| n = n + x; n * y }
end
t { both([1, 2], [3, 4]) }
t { both([1.5, 2], [3, 4]) }
