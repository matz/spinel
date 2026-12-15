# --emit-rbs writes Hash[untyped, untyped] for a Hash whose keys are boxed.
# --rbs read it as a boxed value, not a Hash: the program read back made
# boxed calls the plain build does not, the next --emit-rbs wrote
# `@h: untyped`, and a method annotated `Hash[Integer, untyped]` (the same
# Hash) was refused as disagreeing with it. A box handed to such a
# parameter from a branch that tested it still runs (#613).
class Reg
  def initialize = @h = {}
  def put(k, v) = @h[k] = v
  def h = @h
end
r = Reg.new
r.put(1, "a")
r.put(:b, 2)
p r.h

class Table
  # @rbs (Hash[Integer, untyped]) -> Integer
  def update(values)
    values[0] = :added
    values.size
  end
end
p Table.new.update({1 => "a"})

# @rbs (Hash[untyped, untyped]) -> Integer
def count(h) = h.size
[{1 => "a", :b => 2}, 3, nil].each { |v| p(v.is_a?(Hash) ? count(v) : v) }
p count({1.5 => 1})
