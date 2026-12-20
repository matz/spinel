# A class method whose super reaches a builtin of Class or Module that no arm
# runs on the receiving class (instance_methods with an argument of its own) is
# refused, not answered by the builtin past the method's own body.
class D
  def x; end
  def self.instance_methods(*a) = super(false)
end
p D.instance_methods
