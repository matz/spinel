# A table of Strings made by `map`, then a `map` over it whose block changes
# its elements in place, before the loop that declares them: the table is
# named by that statement ahead of the loop, and a `map` whose block is more
# than the name's interpolation is no read that leaves it as it is, so the
# loop is left as written: an attr_accessor with a name no literal spells,
# refused.
class Config
  A = %w[a]
  B = A.map { |v| "#{v}x" }
  B.map { |v| v.replace("q") }
  B.each { |v| attr_accessor v }
  p B
end
