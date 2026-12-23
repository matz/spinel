# the default inspect asks an instance_variables_to_inspect reopened on Numeric, whose self is boxed
class Numeric
  def instance_variables_to_inspect(d = :@a) = [d]
end
class V < Numeric
  def initialize = (@a = 1; @b = 2)
end
puts V.new.inspect.sub(/0x\h+/, "0x1")
