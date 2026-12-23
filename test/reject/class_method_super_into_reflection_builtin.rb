# A class method whose super reaches Module#instance_methods for a class whose
# own list the run decides (a reopening redefines one of its methods) is
# refused, not answered by a list made ahead of time.
class D
  def x; end
  def self.instance_methods(*a) = super(false)
end
p D.instance_methods
class D
  def x; 1; end
  def y; end
end
p D.instance_methods
