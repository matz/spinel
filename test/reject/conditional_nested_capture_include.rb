# spinel: reject-subclass: include of the builtin module Enumerable under a condition only the run time decides is not supported
# A kept lookup does not make a conditional change to the module's
# builtin ancestry representable, even with deferred capture refusals.
module Inner
  include Enumerable if ARGV.empty?
end
class Parent
  def map = :parent
end
class Child < Parent
  def map = :child
  k = ARGV.empty? ? Child : Parent
  read = -> { k.instance_method(:map) }
  remove_method :map
  p read.call.owner
  include Inner
  p read.call.owner
end
