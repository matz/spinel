# An attr_reader named instance_variables on a value of one of two classes
# returns the Hash in the ivar.
class A
  attr_reader :instance_variables
  def initialize = @instance_variables = { a: 1 }
end
class B
  attr_reader :instance_variables
  def initialize = @instance_variables = { b: 2 }
end
x = ARGV.empty? ? A.new : B.new
h = { z: 0 }
h.merge!(x.instance_variables)
p h
