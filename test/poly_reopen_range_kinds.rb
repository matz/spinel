# A reopened Range#== and Range#% reached through a boxed Range of Floats or
# Strings, and a reopened Range#== called ahead of the builtin's operand
# checks: an Array's ==, index and include? call Range#== for an operand of
# another class.
class Range
  def ==(o) = true
  def %(o) = "mod #{o}"
end

p [1.0..2.0, 0] == [3.0..4.0, 0]
p ["a".."b", 0] == ["c".."d", 0]
p [1..2, 0] == [3..4, 0]
p [1.0..2.0, 0].index(3.0..4.0)
p [1.0..2.0, 0].include?(5.0..6.0)
x = [1.0..2.0, "a".."b", 1..2, 7, "s", nil]
p x[0] == x[3], x[1] == x[3], x[2] == x[3]
p x[2] == x[0], x[2] == x[4], x[2] == x[5], x[4] == x[2]
p [1..2, 0].index(1.0..2.0), [1..2, 0].index("s"), [1..2, 0].index(nil)
p [1..2, 0] == ["s", 0]
p x[2] % 3, x[0] % 3, x[1] % 3
