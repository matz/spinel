# spinel: int64
# `x % K` and `x & K` are as narrow as K where `%` and `&` are the builtin
# ones; a program's own `%` or `&` may return a wider Integer, and the
# accumulator then grows into a Bignum as Ruby's Integer does
class WideMod
  def %(k) = 1152921504606846976
  def &(k) = 1152921504606846976
end
def own_mod(r)
  n = 0; i = 0
  while i < 2; n = n * 256 + (r % 256); i += 1; end
  m = 0; i = 0
  while i < 2; m = (m << 8) | (r & 0xff); i += 1; end
  [n, m]
end
p own_mod(WideMod.new)
