# A program subclass of Time that defines == answers by its own method when
# boxed, ahead of a reopened Time#==: as an Array element, a receiver and
# the right operand of an Integer.
class Time
  def ==(o) = false
end
class Child < Time
  def ==(o) = true
end
a = Child.at(0)
b = Child.at(5)
t = Time.at(0)
p a == 1, a == nil, a == t
p [a, 0].include?(b), [b, 0].index(a), [a, 0][0] == b
p [t, 0].include?(b), [t, 0].index(a), [0, t].include?(a)
p [a] == [b], [t] == [t.dup]
x = [0, a, t]
p x[0] == x[1], x[0] == x[2], x[2] == x[1], x[1] == x[2]
