class Parent
  def example = 1
  protected def shared = 2
  private def hidden = 3
end
class Child < Parent
  def own = 4
end

def inherit(value)
  p :flag
  value
end

def check(flag)
  p Child.method_defined?(:example, flag)
  p Child.public_method_defined?("example", flag)
  p Child.protected_method_defined?(:shared, flag)
  p Child.private_method_defined?(:hidden, flag)
end

check(false)
check(true)
p Child.private_method_defined?(:initialize, inherit(nil))
p Child.method_defined?(:example, inherit(0))
p Child.method_defined?(:own, inherit(false))
p Child.method_defined?(:missing, inherit(true))
p String.private_method_defined?(:puts, inherit(false))
p Array.method_defined?(:map, inherit(false))
p Child.method_defined?(:example, *[])
p Child.method_defined?(:example, *[false])
p Child.method_defined?(:example, *[], false, **{})
begin
  p Child.method_defined?(:example, *[false, true])
rescue ArgumentError => error
  p error.message
end
