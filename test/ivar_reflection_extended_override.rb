# a receiverless instance_variable_get in a module method a class extends,
# where the class defines its own instance_variable_get: the call is the
# class's method
module Reader
  def read = instance_variable_get(:@x)
end

class Custom
  @x = 5
  extend Reader
  def self.instance_variable_get(name) = [:custom, name]
end

p Custom.read
