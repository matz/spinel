# With Time#== and Time#!= both reopened (and the Range pair), a boxed != asks
# the != method before the negated ==.
class Time
  def ==(o) = true
  def !=(o) = true
end
class Range
  def ==(o) = true
  def !=(o) = true
end
def f(x, y) = x != y
vals = [Time.at(1), (1..2), ("a".."b"), 3, nil]
p vals.map { |v| v != nil }
p vals.map { |v| v != 3 }
p vals.map { |v| f(v, nil) }
p vals.map { |v| v == nil }
p vals.map { |v| v.!=(nil) }
