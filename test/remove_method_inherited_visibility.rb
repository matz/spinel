class Parent
  def run = 1
  private def hidden = 2
end

class Child < Parent
  private def run = 3
  attr_reader :hidden
end
class Leaf < Child; end

p Child.private_method_defined?(:run), Leaf.public_method_defined?(:run)
p Child.public_method_defined?(:hidden), Child.new.respond_to?(:hidden)

class Child
  remove_method :run, :hidden
end

p Child.private_method_defined?(:run), Leaf.public_method_defined?(:run)
p Child.public_method_defined?(:hidden), Child.new.respond_to?(:hidden)
p Child.private_method_defined?(:hidden), Child.new.run

module Actions
  protected def act = 4
end
class Host
  include Actions
  def act = 5
  remove_method :act
end
p Host.protected_method_defined?(:act), Host.public_method_defined?(:act)

# A prepend can hide a local method without changing its visibility.
module Cover
  def edit = 6
end
class Covered
  protected def edit = 7
  prepend Cover
end
p Covered.public_instance_methods(false).include?(:edit)
p Covered.protected_instance_methods(false).include?(:edit)
