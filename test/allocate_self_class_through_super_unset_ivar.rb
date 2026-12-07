# self.class.allocate in a parent's method reached through a child's super
# allocates the child: an ivar only the child's initialize sets reads nil
class Base
  def twin = self.class.allocate
end
class Child < Base
  def initialize = @k = true
  def twin = super
  def k = @k
end
p Child.new.twin.k
p Child.new.k
