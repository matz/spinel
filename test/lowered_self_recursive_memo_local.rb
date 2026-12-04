# A self-recursive yielding method is emitted as one function taking the
# block as a proc. Its value is its own tail, an empty Array typed only
# after that: the Array, not the Integer slot declared for a return not
# typed yet.
def walk(n, m, &b)
  walk(n - 1, m, &b) if n > 0
  yield m
  m
end

m = []
p walk(2, m) { |a| a << 1 }
