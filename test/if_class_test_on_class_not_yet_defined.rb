# `if v.is_a?(K)` / `K === v` on a settled local is decided at compile time,
# but a K read before its class is defined is CRuby's NameError there: the
# test stays and raises, rather than answering the arm not taken.
def via_case_eq(v)
  Later === v ? :matched : :miss
rescue NameError => e
  e.class
end

def via_is_a(v)
  v.is_a?(Later) ? :matched : :miss
rescue NameError => e
  e.class
end

p via_case_eq([1])
p via_is_a([1])

class Later; end

p via_case_eq([1])
p via_is_a([1])
