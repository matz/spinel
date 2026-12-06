# Verify seed_value_only complete-vs-capped memoization: when the left operand
# of `||` hits the depth cap on a shared helper, a shorter path on the right
# operand still re-walks the helper and proves the expression always truthy.
class SeedValueCapTest
  def leaf = true
  def shared = leaf
  def d1 = shared
  def d2 = d1
  def d3 = d2
  def d4 = d3
  def d5 = d4
  def d6 = d5

  #: () -> String
  def top
    (d6 || shared) && "ok"
  end
end

p SeedValueCapTest.new.top
