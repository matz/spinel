class Parent
  def run = :parent
end

class Child < Parent
  def saved = :child
  alias run saved
end
p Child.public_method_defined?(:run, false)
class Child
  remove_method :run
end
p Child.public_method_defined?(:run, false)
p Child.public_method_defined?(:saved, false)
p Child.new.run, Child.new.saved

module Cover
  def work = :cover
end
class Wrapped < Parent; end
p Wrapped.method_defined?(:work, false)
class Wrapped
  prepend Cover
  def work = :local
end
p Wrapped.method_defined?(:work, false)
class Wrapped
  remove_method :work
end
p Wrapped.method_defined?(:work, false)
p Wrapped.instance_methods(false).include?(:work)
p Wrapped.method_defined?(:work), Wrapped.new.work

# A class body in an argument that defines initialize_copy is unplaced.
# Its visibility changes can restore removed entries only after it runs.
class Base
  private def hidden = 1
  def visible = 2
end
class Derived < Base
  def original = 3
  alias hidden original
  alias visible original
  remove_method :hidden, :visible
end
p Derived.public_method_defined?(:hidden, false)
p Derived.public_method_defined?(:visible, false)
p(class Derived
  def initialize_copy(other) = super
  public :hidden
  private :visible
  self
end)
p Derived.public_method_defined?(:hidden, false)
p Derived.private_method_defined?(:visible, false)
p Derived.private_method_defined?(:hidden, false)
p Derived.public_method_defined?(:visible, false)
