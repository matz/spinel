# The default inspect asks an instance_variables_to_inspect whose
# parameters all have defaults, as it asks one that takes none
class A
  def initialize = (@a = 1; @b = 2; @c = 3)
  private def instance_variables_to_inspect(keep = :@c) = [:@a, keep]
end
class K
  def initialize = (@a = 1; @b = 2)
  def instance_variables_to_inspect(*rest, only: :@b, **opts) = [only, *rest]
end
class D < A
  def initialize = (super; @d = 4)
end

puts A.new.inspect.sub(/0x\h+/, "0x1")
puts K.new.inspect.sub(/0x\h+/, "0x1")
puts D.new.inspect.sub(/0x\h+/, "0x1")
p [A.new].inspect.include?("@b")
