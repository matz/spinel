# spinel: int64
# to_i(base) on a value whose class is not known, beside classes of the program with a to_i that takes an argument, is
# private or is undefined.
class Own; def to_i(b = 10) = b; end
class Priv; private def to_i = 1; end
class Un < Priv; undef to_i; end
class Prot; protected def to_i = 1; end
class Plain; end
def go(*a) = yield(*a)
def t = (p yield) rescue puts("#{$!.class}: #{$!.message}")
`true`
[[1, 2], { a: 1 }, :a, true, 1..2, nil, 5, 2.5, 2**70, "7", $stdout, $?, Own.new, Priv.new, Un.new, Prot.new, Plain.new].each do |x|
  t { go(x, 16, &:to_i) }
  t { x.to_i(16) }
end
