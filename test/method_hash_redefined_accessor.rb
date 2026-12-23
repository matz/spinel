# A Method of an accessor that a later def replaces still finds the Hash
# entry of an equal Method taken from a mixed array, and the other way round.
class Parent
  attr_accessor :value
  def initialize(value) = @value = value
end
class Child < Parent
  def value = 10
end

parent = Parent.new(4)
child = Child.new(3)
direct = parent.method(:value)
held = [parent, "s"].first.method(:value)
again = Parent.instance_method(:value).bind(parent)
p direct == held, held == direct, direct.hash == held.hash
p({direct => 1}[held], {held => 2}[direct])
p again == held, again.hash == held.hash, {again => 3}[held]

writer = parent.method(:value=)
held_writer = [parent, "s"].first.method(:value=)
p writer == held_writer, writer.hash == held_writer.hash, writer == direct
p({direct => 1, held => 2, writer => 3, held_writer => 4}.size)

class Parent
  def value = 77
end
now = parent.method(:value)
p now == direct, direct.call, now.call
p child.method(:value).super_method.call

# A reader over an inherited def is the same method when declared again.
class Base
  def size = 1
end
class Sized < Base
  attr_reader :size
  def initialize(size) = @size = size
end
sized = Sized.new(5)
first = sized.method(:size)
class Sized
  def size = 2
  attr_reader :size
end
second = sized.method(:size)
class Sized
  def size = 9
end
p first == second, first.hash == second.hash, {first => 1}[second]
p first == sized.method(:size)
p sized.method(:size).super_method.call
