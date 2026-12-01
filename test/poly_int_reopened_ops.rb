# A program's own Integer#+, Integer#* and Integer#< take precedence over
# the builtin operators on a boxed Integer pair, as they do on a typed one.
class Integer
  def +(o) = 42
  def *(o) = 40
  def <(o) = :lt
  def >=(o) = :ge
end

vals = [7, 3, nil]
a = vals[0]
b = vals[1]
p a + b, a * b, a < b, a >= b
p a - b, a <= b, a > b
p 7 + 3, 7 * 3, 7 < 3, 7 >= 3
