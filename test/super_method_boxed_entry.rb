class Base
  def read = :base
end
class Child < Base
  def read = :child
end
class Other < Base
  def read = :other
end
def capture(x)
  x.method(:read)
end
a = capture(Child.new)
b = capture(Other.new)
class Child
  def read = :later
end
p [a].first.super_method.call
p [b].first.super_method.call
p [capture(Child.new)].first.super_method.call

# The function can be used solely as a key for finding a live parent.
class Early
  def label = :old
end
class Late < Early
  def label = :child
end
object = Late.new
object = 1 unless ARGV.empty?
m = object.method(:label)
p [m].first.super_method.call
class Early
  def label = :new
end
p [m].first.super_method.call
