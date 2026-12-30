# The override yields one value, so to_s receives no base argument.
class Base
  def min = yield(10, 2)
  def part = yield("hello", 1)
end
class Sub < Base
  def min = yield(10)
  def part = yield("hello", 1, 2)
end
[Base.new, Sub.new].each do |o|
  p o.min(&:to_s)
  p o.part(&:slice)
end
