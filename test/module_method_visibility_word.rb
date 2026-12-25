# A visibility word run by a method of an extended module changes the class
# that extended it.
module Hide
  def hide = private(:b)
  def show = public(:b)
  def guard = protected(:b)
  def pick(flag) = flag ? private(:b) : public(:b)
  def two = private(:to_s, :c=)
end
class A
  extend Hide
  attr_accessor :c
  def b = :a
  def peek(other) = other.b
end
p A.new.b
A.hide
p A.private_method_defined?(:b), A.new.respond_to?(:b)
p((A.new.b rescue $!.class))
p A.new.send(:b)
A.show
p A.new.b
A.guard
p A.new.peek(A.new)
p((A.new.b rescue $!.class))
A.pick(false)
p A.new.b
A.pick(true)
p((A.new.b rescue $!.class))
p A.two
p((A.new.public_send(:c=, 1) rescue $!.class))

class Body
  extend Hide
  def b = :body
  hide
end
p((Body.new.b rescue $!.class))
class Sub < Body; end
p((Sub.new.b rescue $!.class))

module Str
  def hide = private("b")
end
class Named
  extend Str
  def b = :named
end
p Named.hide
p((Named.new.b rescue $!.class))
