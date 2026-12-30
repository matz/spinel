# Kernel's method answers for an object until the def of its own has run, and for a dup.
class A
  def initialize = @v = 1
end
o = A.new
p o.instance_variables, o.is_a?(A), o.respond_to?(:zork), o.instance_of?(A), o.class
def o.instance_variables = [:own]
def o.is_a?(k) = :own
def o.respond_to?(*a) = :own
def o.instance_of?(k) = :own
def o.class = :own
p o.instance_variables, o.is_a?(A), o.respond_to?(:zork), o.instance_of?(A), o.class
d = o.dup
p d.instance_variables, d.is_a?(A), d.respond_to?(:zork), d.instance_of?(A), d.class
