# A protected method a subclass defines, called from a method of the
# superclass, goes to method_missing when self is no instance of the
# subclass.
class Base
  def call(o) = o.items
  def method_missing(n, *a) = n == :items ? :mm : super
  def respond_to_missing?(n, ip = false) = n == :items || super
end

class Lazy < Base
  protected def items = [1]
end

class Other < Base
  def items = [2]
end

p Base.new.call(Lazy.new)
p Base.new.call(Other.new)
p Other.new.call(Lazy.new)
p Other.new.call(Other.new)
