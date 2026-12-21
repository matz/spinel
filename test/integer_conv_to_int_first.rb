# spinel: int64
# Kernel#Integer answers what to_int answers when that is an Integer, and
# asks to_i only when it is not: a to_i that answers a Bignum does not make
# the answer of an object whose to_int answers an Integer one
class A
  def to_int = 1
  def to_i(x = 0) = 1180591620717411303424
end
class B
  def to_int = 2
  def to_i = 1180591620717411303424
end
class N
  def to_int = nil
  def to_i = 1180591620717411303424
end
p Integer(A.new).equal?(1), Integer(B.new).equal?(2)
p(case Integer(A.new) when 1 then :one else :other end)
p(case Integer(B.new) when 2 then :two else :other end)
p Integer(A.new).object_id == 1.object_id
p Integer(A.new) + 1, Integer(B.new) * 3
p Integer(N.new), Integer(N.new).class
