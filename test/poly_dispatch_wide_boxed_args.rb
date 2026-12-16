# The receiver and 256 boxed arguments used to become a 257-parameter
# dispatch helper. GCC 13 at -O2 lost the last value. Keep the arguments
# explicit so this exercises the call itself, without a splat.
class A
  def pick(*xs) = [xs.size, xs.first, xs.last]
end
class B
  def pick(*xs) = xs
end
$n = 0
def t = (($n += 1) > 0 ? $n : :no)
v = [A.new, B.new, 1][0]
p v.pick(
  t, t, t, t, t, t, t, t, t, t, t, t, t, t, t, t,
  t, t, t, t, t, t, t, t, t, t, t, t, t, t, t, t,
  t, t, t, t, t, t, t, t, t, t, t, t, t, t, t, t,
  t, t, t, t, t, t, t, t, t, t, t, t, t, t, t, t,
  t, t, t, t, t, t, t, t, t, t, t, t, t, t, t, t,
  t, t, t, t, t, t, t, t, t, t, t, t, t, t, t, t,
  t, t, t, t, t, t, t, t, t, t, t, t, t, t, t, t,
  t, t, t, t, t, t, t, t, t, t, t, t, t, t, t, t,
  t, t, t, t, t, t, t, t, t, t, t, t, t, t, t, t,
  t, t, t, t, t, t, t, t, t, t, t, t, t, t, t, t,
  t, t, t, t, t, t, t, t, t, t, t, t, t, t, t, t,
  t, t, t, t, t, t, t, t, t, t, t, t, t, t, t, t,
  t, t, t, t, t, t, t, t, t, t, t, t, t, t, t, t,
  t, t, t, t, t, t, t, t, t, t, t, t, t, t, t, t,
  t, t, t, t, t, t, t, t, t, t, t, t, t, t, t, t,
  t, t, t, t, t, t, t, t, t, t, t, t, t, t, t, t
)
