# The program's own Proc#call and Proc#[] answer, and the lambda's body does not run
$other = other = [7, 8]
$floats = floats = [7.5, 8.5]
class Proc
  def call(*) = $other
  def [](*) = $floats
end

a = [3, 1]
f = -> { a }
c = f.call
c[c.size + 2] = 9
i = 0
while i < other.size
  v = other[i]
  p v
  i += 1
end

g = ->(x) { x }
d = g[a]
d[d.size + 2] = 9.5
i = 0
while i < floats.size
  v = floats[i]
  p v
  i += 1
end
p a
