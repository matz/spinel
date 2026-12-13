class Integer
  def ==(o) = (puts "Integer =="; equal?(o))
end
class Range
  alias ne_b !=
  def ==(o) = (puts "Range =="; true)
  def !=(o) = (puts "Range !="; true)
end
r = (1..2)
o = [5, nil][0]
p r.ne_b(o)
p r != o
class Time
  alias ne_b !=
  def ==(o) = (puts "Time =="; true)
  def !=(o) = (puts "Time !="; true)
end
t = Time.at(1)
q = [Time.at(2), nil][0]
p t.ne_b(q)
p t != q
x = [r.ne_b(o)]
p x
y = [t.ne_b(q), r.ne_b(o)]
p y
