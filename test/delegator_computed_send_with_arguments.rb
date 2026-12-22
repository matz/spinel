# A computed-name send inside a method of Delegator passes the arguments
# after the name on, to an own method of a subclass, to a Delegator method
# and to the delegate through method_missing.
require "delegate"

module Tryable
  def try(*args) = public_send(*args)
end
class Object; include Tryable; end
class Delegator; include Tryable; end

class W < SimpleDelegator
  def add(x) = [:add, x]
end
w = W.new([1, 2])
p w.try(:add, 5)
p w.try(:include?, 2)
p w.try(:fetch, 0)

d = SimpleDelegator.new("abc")
p d.try(:==, "abc")
p d.try(:!=, "x")
p d.try(:eql?, "abc")
p d.try(:length)
