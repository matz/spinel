# An Enumerable method on a boxed receiver runs Enumerable's, or Array's index, where Object or Kernel has a method
# of the program's by the name; a value with no such method of its own runs the program's
class Object
  def take_while(*a, &b) = :own
  def flat_map(*a, &b) = :own
  def index(*a, &b) = :own
end
module Kernel
  def group_by(*a, &b) = :own
  def one?(*a, &b) = :own
end
class Inc
  include Enumerable
  def each = (yield 3; yield 1; yield 2)
end
class Plain; end
r = []
blk = proc { |v| r << v; r.size.odd? }
[[3, 1, 2], {a: 1}, (1..3), Inc.new, 2, Plain.new, nil].each do |x|
  next unless x
  p x.take_while { |v| v }, x.flat_map { |v| [v] }, x.group_by { 1 }, x.one? { true }
  p x.take_while(&blk), x.index { true }
end
p "ab".then { [_1, nil][0] }.take_while { true }
p r.size, [3, 1].take_while { _1 > 2 }, Inc.new.flat_map { [_1] }
