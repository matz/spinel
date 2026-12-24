# operators that an object answers by method_missing
class Attr
  def method_missing(n, *a) = [n, *a]
  def respond_to_missing?(*) = true
end
a = Attr.new
p a > 3, a < 3, a >= 1, a <= 1, a + 1, a - 1, a * 2, a / 2, a % 2, a ** 2, a.>(3), a.send(:+, 1), a.public_send(:<, 2), +a, -a, ~a, a & 1, a << 1, a[1], (a == 1), (a != 1), (a <=> 1), a === a
b = Attr.new; b += 4; p b
class C2; include Comparable; def <=>(o) = 1; def method_missing(n, *a) = [:mm, n]; end
p C2.new > C2.new, C2.new + 1
class Plain; end
p (Plain.new > 1 rescue $!.message), (Plain.new + 1 rescue $!.message)
class BO < BasicObject; def method_missing(n, *a) = [:bo, n]; end
p BO.new > 1, BO.new + 2, BO.new == 1
class St2 < Struct.new(:x); def method_missing(n, *a) = [:st, n]; end; p St2.new(1) + 1, St2.new(1) > 2

