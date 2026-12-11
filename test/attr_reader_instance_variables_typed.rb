# An attr_reader named instance_variables is the class's own method. The
# builtin Object#instance_variables must not answer the call.
class Defn
  attr_reader :instance_variables
  def initialize = @instance_variables = {}
end
d = Defn.new
d.instance_variables.merge!({ a: 1 })
p d.instance_variables
