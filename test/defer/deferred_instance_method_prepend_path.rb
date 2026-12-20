# The inner prepend does not hide Parent#map until Child includes Outer.
# spinel: defer-refusals: 1:Parent
# spinel: defer-message: instance_method of a builtin method
module Inner
  include Enumerable
end
module Outer
  prepend Inner
end
class Parent
  def map = :parent
end
class Child < Parent
  def map = :first
  k = ARGV.empty? ? Child : Parent
  read = -> { k.instance_method(:map) }
  remove_method :map
  p read.call.owner
  include Outer
  p read.call.owner
end
