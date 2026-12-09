# A `...` forwarder of `to_ary` no call names, reached only through the
# implicit conversion of a multiple assignment, a block's destructuring
# or flatten, takes what the runtime passes (ActiveSupport's
# Inflections::Uncountables delegates it to an Array).
class Members
  include Enumerable
  def initialize = @members = ["a", "b"]
  def each(...) = @members.each(...)
  def to_a(...) = @members.to_a(...)
  def to_ary(...) = @members.to_ary(...)
end

first, second = Members.new
p first
p second
[Members.new].each { |x, y| p [x, y] }
p [[1], Members.new].flatten
p Members.new.map(&:upcase)
