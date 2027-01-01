# A program's own Float#+, Float#* and Float#< take precedence over the
# builtin operators on a boxed pair, as they do on a typed one.
class Float
  def +(o) = 42
  def *(o) = 40
  def <(o) = :lt
  def >=(o) = :ge
end

vals = [7.5, 3.5, 2, nil]
a = vals[0]
b = vals[1]
i = vals[2]
p a + b, a * b, a < b, a >= b
p a - b, a <= b, a > b
p a + i, a * i, a < i, a - i
p i + a, i * a, i < a, i - a
p 7.5 + 3.5, 7.5 * 3.5, 7.5 < 3.5, 7.5 >= 3.5
