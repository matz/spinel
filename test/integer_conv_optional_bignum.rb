# spinel: int64
# Kernel#Integer of an object whose #to_int or #to_i takes only optional
# parameters and answers a Bignum carries the Bignum, as it does for one
# with no parameters
class B
  def to_int(s = 0) = 1180591620717411303424 + s
end
class Bk
  def to_int(s: 1) = 36893488147419103232 + s
end
class Bi
  def to_i(s = 2) = 147573952589676412928 * s
end
class Small
  def to_int(s = 3) = s
end
p Integer(B.new)
p Integer(Bk.new)
p Integer(Bi.new)
p Integer(Small.new)
p Integer(B.new, exception: false)
p Integer(B.new) + 1
p Integer(Small.new) + 1
