# A Rational or Complex reopening's == and comparisons answer for a value
# held boxed, as they do for a typed one.
class Rational
  def ==(o) = :rat_eq
  def <(o) = :rat_lt
  def foo = :f
end
class Complex
  def ==(o) = :cpx_eq
end
x = 2r
x = "s" if ARGV.size > 99
p x.foo
p x == 2r
p x != 2r
p x < 3
p x > 1
p 2r == 2
p 2r < 3
z = Complex(1, 2)
z = "s" if ARGV.size > 99
p z == Complex(1, 2)
p z != 1
y = 2
y = "s" if ARGV.size > 99
p y == 2r
p [x].include?(2r)
p "s" == x
