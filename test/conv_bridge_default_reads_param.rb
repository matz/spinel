# A conversion method whose default reads an earlier parameter, or the
# object, converts it: where the run time holds it (a boxed operand) and
# where the compiler knows its class, its defaults run in order on it
class I
  def to_int(a = 2, b = a * 3) = b
end

class F
  def to_f(a = 1.5, b: a * 2) = b
end

class S
  def to_str(a = "x", b = a + "y") = b
end

class N
  def initialize(n) = @n = n
  def to_int(a = @n, b = a + 1) = b
end

class R
  def to_r(a = 3, b = Rational(1, a)) = b
end

objs = [I.new, F.new, S.new, N.new(9), R.new]
p Integer(objs[0])
p Float(objs[1])
p String(objs[2])
p "a" + objs[2]
p Integer(objs[3])
p [1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11][objs[3]]
p Rational(objs[4])
p Integer(N.new(4)) + Integer(I.new)
p [1, 2, 3, 4, 5, 6, 7, 8][I.new]
p "a" + S.new
p "abc" * N.new(1)
p Rational(R.new)
