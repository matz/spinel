# `a[i] op= v` and `h[k] op= v` on an element whose class has no such operator:
# method_missing takes the call; without one it is NoMethodError.
class Rec
  def method_missing(name, *args) = [name, *args]
  def respond_to_missing?(*) = true
end

class Below < Rec
end

class Minus
  def method_missing(name, *args) = [:missing, name, *args]
  def respond_to_missing?(*) = true
  def -(other) = [:own, other]
end

class Bare
end

a = [Rec.new]
a[0] **= 2
p a
a = [Rec.new, 5]
a[0] -= 2
a[1] -= 2
p a
a = [Rec.new]
r = (a[0] <<= 3)
p r, a
a = [Below.new]
a[-1] += 1
p a

i = 0
a = [Rec.new]
a[(i += 1; 0)] |= 2
p a, i

h = { a: Rec.new, b: 1 }
h[:a] += 1
h[:b] += 1
p h
h = { "x" => Rec.new }
h["x"] ^= 4
p h

nested = [[Rec.new]]
nested[0][0] %= 2
p nested

def on_param(list)
  list[0] *= 3
  list
end
p on_param([Rec.new]), on_param([7])

many = Array.new(2) { Rec.new }
many.each_index { |j| many[j] /= 2 }
p many

m = [Minus.new, Minus.new]
m[0] -= 1
m[1] += 1
p m

b = [Bare.new]
begin
  b[0] += 1
rescue NoMethodError => e
  puts e.message
end

counts = Hash.new(0)
"abca".each_char { |c| counts[c] += 1 }
p counts
