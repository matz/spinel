# Object's include that comes first stands in front of Kernel, whatever Kernel includes later.
module N
  def format(*a) = "n"
end
class Object
  include N
end
class A
  include N
  def go = format("%d", 1)
end
module Kernel
  include N
end
class B
  def go = format("%d", 2)
end
p format("%d", 3), A.new.go, B.new.go
