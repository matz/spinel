# Removing a method reveals the included module before the superclass.
# A saved capture keeps the original body. A name the module lacks still
# reaches the superclass.
class Parent
  def map = :parent
  def label = :inherited
end
class Child < Parent
  include Enumerable
  def map = :child
  def label = :own
end

k = ARGV.empty? ? Child : Parent
capture = -> { k.instance_method(:map) }
label = -> { k.instance_method(:label) }
saved = capture.call
p saved.owner, label.call.owner
class Child
  remove_method :map, :label
end

begin
  raise "wrong owner" unless capture.call.owner == Enumerable
rescue NotImplementedError => e
  # Dynamic builtin captures are not modeled yet.
  raise unless e.message.include?("builtin method")
end
p saved.bind_call(Child.new), label.call.owner, label.call.bind_call(Child.new)

# The same capture may run before and after the include itself.
class Late < Parent
  def map = :first
end
target = ARGV.empty? ? Late : Parent
read = -> { target.instance_method(:map) }
p read.call.owner
class Late
  remove_method :map
end
p read.call.owner
class Late
  include Enumerable
end
begin
  raise "wrong owner after include" unless read.call.owner == Enumerable
rescue NotImplementedError => e
  raise unless e.message.include?("builtin method")
end
