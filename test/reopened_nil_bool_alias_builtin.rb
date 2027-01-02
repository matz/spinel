# An alias taken ahead of a method the program gives NilClass, TrueClass or
# FalseClass keeps naming the builtin's.
class NilClass
  alias old_eq ==
  alias_method :old_to_s, :to_s
  def ==(other) = other.equal?(:none) || old_eq(other)
  def to_s = "nil" + old_to_s
end
class TrueClass
  alias old_eq ==
  alias old_and &
  def ==(other) = other.equal?(:yes) || old_eq(other)
  def &(other) = other == :yes || old_and(other)
end
class FalseClass
  alias_method :old_inspect, :inspect
  def inspect = "<" + old_inspect + ">"
end

x = [nil, 1][ARGV.size]
t = [true, 1][ARGV.size]
p nil == :none, nil == 1, nil == nil, x == 1, x == :none
p nil === :none, nil === 1, [1, 2].any?(nil), (1 in nil)
p true == :yes, true == 1, t == 1, t == true, true === 1, true & nil
puts nil.to_s, x.to_s, false.inspect
