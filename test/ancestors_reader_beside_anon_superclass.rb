# A reader or method of the program's named `ancestors` (or `superclass`)
# answers a call on an instance, though another class of the program has an
# anonymous superclass (Struct.new) whose ancestors spinel cannot name.
class Row < Struct.new(:value)
end

class Group
  attr_reader :ancestors, :superclass
  def initialize
    @ancestors = ["ok"]
    @superclass = :none
  end
  def items
    ancestors.map { |x| x.upcase }
  end
  def sup = self.superclass
end

g = Group.new
p g.items
p g.ancestors
p g.superclass
p g.sup
p g.send(:ancestors)
p Row.new(1).value
