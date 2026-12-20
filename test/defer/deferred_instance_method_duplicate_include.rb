# The parent's conditional include keeps the builtin behind its own
# definition. Without it, the child's include introduces a new answer.
# spinel: defer-refusals: 2:Parent Parent Other
# spinel: defer-message: instance_method of a builtin method
module Lists
  include Enumerable
end
class Parent
  def map = :parent
  include Lists if ARGV.empty?
end
class Child < Parent
  k = ARGV.empty? ? Child : Parent
  read = -> { k.instance_method(:map) }
  p read.call.owner
  include Enumerable
  p read.call.owner
end
class Other
  def map = :other
  include Lists unless ARGV.empty?
end
class Branch < Other
  k = ARGV.empty? ? Branch : Other
  read = -> { k.instance_method(:map) }
  p read.call.owner
  include Enumerable
  p read.call.owner
end
