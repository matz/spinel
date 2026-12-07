# A super in a method other than initialize runs the parent's method of
# that name, not its initialize; and an allocated subclass object reads the
# parent's unset ivar as nil
class Base
  def initialize = @v = 1
  def setup = nil
  def v = @v
end
class Child < Base
  def setup
    super
  end
end
o = Child.allocate
o.setup
p o.v
p Child.new.v
