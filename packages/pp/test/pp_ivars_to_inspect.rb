# A public instance_variables_to_inspect names the ivars that pp lists, sorted;
# a private one is not called, as in CRuby's pretty_print_instance_variables.
require "pp"

class Listed
  def initialize = (@b = 1; @a = 2; @c = 3)
  def instance_variables_to_inspect = [:@c, :@a]
end

class Hidden
  def initialize = (@b = 1; @a = 2)
  private def instance_variables_to_inspect = [:@b]
end

class Unset
  def initialize = @b = 1
  def instance_variables_to_inspect = [:@b, :@zz]
end

class Nothing
  def initialize = @b = 1
  def instance_variables_to_inspect = []
end

class Wide
  def initialize = (@name = "a" * 40; @other = "b" * 40; @skip = 1)
  def instance_variables_to_inspect = [:@name, :@other]
end

def masked(obj) = obj.pretty_inspect.gsub(/0x\h+/, "0xADDR")

print masked(Listed.new)
print masked(Hidden.new)
print masked(Unset.new)
print masked(Nothing.new)
print masked(Wide.new)
