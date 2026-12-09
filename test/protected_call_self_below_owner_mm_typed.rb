# The receiver's class is known (only Lazy values are passed).
class Base
  def call(o) = o.items
  def method_missing(n, *a) = n == :items ? :mm : super
  def respond_to_missing?(n, ip = false) = n == :items || super
end

class Lazy < Base
  protected def items = [1]
end

p Base.new.call(Lazy.new)
