class A
  def get(n) = instance_variable_get(n)
end
class B < A
  def initialize; @x = 5; end
end
p B.new.get(["@", "x"].join)
p B.new.get("@x")
p B.new.instance_variable_get(["@", "x"].join)
p B.new.instance_variables
