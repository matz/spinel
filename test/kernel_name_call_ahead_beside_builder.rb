# A call of a Kernel function's name ahead of the class's own def of it, in a
# program where the block of a Struct.new or a Class.new has such a def too:
# the block's is of the class it makes, and no sign of the caller's.
class A
  def go = puts("a")
end
A.new.go
class A
  def puts(*a) = print("own\n")
end
A.new.go
S = Struct.new(:x) do
  def puts(*a) = nil
end
A.new.go
D = Data.define(:x) do
  def puts(*a) = print("data ", x, "\n")
  def go = puts(1)
end
D.new(x: 1).go
A.new.go
# a class made below A has its def from the start
B = Class.new(A) do
  def puts(*a) = print("below\n")
end
A.new.go
B.new.go
# one below a class so made
class C < Struct.new(:x) do
  def puts(*a) = print("struct\n")
end
  def go = puts(1)
end
C.new(1).go
C.new(1).puts
A.new.go
puts "end"
