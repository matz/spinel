# An alias of a builtin's method that the class then redefines answers
# the builtin's on a boxed receiver.
class Integer
  alias orig_abs abs
  def abs = "int-abs"
  alias_method :orig_pow, :pow
  def pow(x) = "mine"
end
class Float
  alias orig_floor floor
  def floor = "flt-floor"
end
class String
  alias orig_upcase upcase
  def upcase = "str-up"
  def succ = "own-succ"
  alias orig_succ succ
end
vals = [-3, 2.5, "ab"]
p vals[0].orig_abs, vals[0].abs, vals[0].orig_pow(2), vals[0].pow(2)
p vals[1].orig_floor, vals[1].floor
p vals[2].orig_upcase, vals[2].upcase, vals[2].orig_succ
p(-3.orig_abs, 2.5.orig_floor, "ab".orig_upcase, "ab".orig_succ)
