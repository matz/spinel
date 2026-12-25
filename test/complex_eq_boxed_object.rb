# Complex#==, #=== and #!= ask the == of a boxed exception or program object.
class MyErr < StandardError
  def ==(o) = o == 2i || o == 5
end
def pick(n) = n == 0 ? 3 : (begin; raise MyErr, "x"; rescue => e; e; end)
c = 2i
v = pick(1)
p c == v, c != v, c === v
p 5 == v, 5 != v, 5 === v
p 5.0 == v, 5.0 != v, 5.0 === v
p 5r == v, 5r != v, 5r === v
p 3i == v, 3i != v, 3i === v
w = pick(0)
p c == w, c != w, c === w
p 3 == w, 3r == w, 3.0 == w, Complex(3, 0) == w
begin
  raise MyErr, "y"
rescue => e
  p c == e, c != e, c === e
end
b = [c, 5, 5.0, 5r, 2**70]
b.each { |x| p x == v, x != v, x === v }
x = [v, "s", nil, :a, 1.5]
x.each { |y| p c == y, c != y, c === y }
class Obj
  def ==(o) = o == 2i
end
class Plain
end
def pick2(n) = [Obj.new, Plain.new, "s", nil, 2, 2i, 2.0, :a, [1], {a: 1}, Object, (1..2)][n]
c = 2i
d = Complex(2, 0)
12.times do |i|
  v = pick2(i)
  p [i, c == v, c != v, c === v, d == v, d != v, d === v]
end
