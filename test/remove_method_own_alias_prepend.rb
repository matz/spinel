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
