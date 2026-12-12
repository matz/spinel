# An attr_reader named ancestors, called on a value of one of two classes,
# returns the ivar, not the builtin ancestors list.
class Anc
  attr_reader :ancestors
  def initialize(a) = @ancestors = a
end
class Defn
  attr_reader :ancestors
  def initialize(a) = @ancestors = a
end
d = ARGV.empty? ? Defn.new(Anc.new([1, 2])) : Anc.new([3])
p d.ancestors.ancestors
