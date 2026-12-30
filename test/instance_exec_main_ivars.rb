# instance_exec and instance_eval with no receiver at the top level run their
# block on main, whose instance variables it reads and writes.
@count = 7
p instance_exec { @count }, instance_eval { @count }, self.instance_exec { @count }
instance_exec(9) { |x| @count = x; @other = x + 1 }
p @count, @other
def sorted(list, key)
  @key = key
  instance_exec { list.sort_by(&@key) }
end
p sorted([3, 1, 2], proc { |x| x }), sorted([3, 1, 2], proc { |x| -x })
p [1, 2].map { |x| instance_exec { x + @count } }
held = instance_exec { proc { @other } }
@other = 11
p held.call
instance_eval { (@list ||= []) << 1 }
p @list
class Holder
  def initialize = @count = 4
  def read = instance_exec { @count }
  def of(v) = v.instance_exec { @count }
end
p Holder.new.read, Holder.new.of(5), Holder.new.of(Holder.new)
p 5.instance_exec { @count }, instance_exec { 5.instance_exec { @count } }
# a write of another kind, a conditional one, and a block inside a block
@kind = 0
instance_exec { @kind = "text" }
p @kind
instance_exec { @list ||= []; @list << 1 }
p @list
p instance_exec { instance_exec { @kind } }, instance_exec { [1].map { |v| instance_eval { [v, @kind] } } }
instance_exec { instance_exec { @kind = :inner } }
p @kind, instance_exec { [3.instance_exec { @kind }, @kind] }
class Holder
  def initialize = (@kind = :own)
end
p Holder.new.instance_exec { @kind }, @kind
