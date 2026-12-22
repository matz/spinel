# spinel: int64
# Under --int-overflow=promote a to_int that may answer a Bignum is typed
# boxed: Kernel#Integer carries its answer, the Bignum or the Integer, and
# does not ask to_i, whether to_i answers a Bignum or the class has none
class B
  def initialize(n) = @n = n
  def to_int = @n * 4611686018427387904
  def to_i = 1180591620717411303424
end
class D
  def initialize(n) = @n = n
  def to_int = @n * 4611686018427387904
end
class C
  def initialize(n) = @n = n
  def to_int = @n + 1
  def to_i = 1180591620717411303424
end
p Integer(B.new(16)), Integer(D.new(16)), Integer(C.new(4))
p Integer(B.new(16)).class, Integer(B.new(16)) + 1
p Integer(D.new(16), exception: false)
p (1..Integer(C.new(2))).to_a, [7, 8, 9][Integer(C.new(1))]
p "ab" * Integer(C.new(1)), Integer(C.new(4)).equal?(5)
p(case Integer(C.new(4)) when 5 then :five else :other end)
3.upto(Integer(C.new(3))) { |i| p i }
Integer(C.new(1)).times { |i| p i }
p Array.new(Integer(C.new(1)), 0), format("%03d", Integer(C.new(6)))
