# A computed-name send inside a method of Delegator (ActiveSupport's try is
# one, through public_send(*args)) reaches the method_missing that forwards
# to the delegate, a keyword splat on its forward included.
require "delegate"

module Tryable
  def try(*args, &b) = public_send(*args, &b)
end
class Object; include Tryable; end
class Delegator; include Tryable; end

d = SimpleDelegator.new("abc")
p d.try(:length)
p d.try(:upcase)
p "x".try(:size)

class Delegator
  def via_send(name) = __send__(name)
  def via_public(name) = public_send(name)
end
p d.via_send(:size)
p d.via_public(:size)
