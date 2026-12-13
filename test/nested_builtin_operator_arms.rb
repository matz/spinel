# A builtin-only read of a nested argument must reuse its answer
# within the query, even when the program also supplies the operator.
class Own
  def +(other) = other
end
def total(x)
  x + (x + (x + (x + (x + (x + (x + (x + (x + (x + (x + (x + (x + (x + (x + (x + (1))))))))))))))))
end
p total(1), total(Own.new)
