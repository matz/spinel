# A program's own def that opens with a class test (is_a?) is not a reopened builtin's
# method: an Array or String subclass keeps its builtin's inspect.
class Object
  def inspect
    if is_a?(String) then "OBJ-S" else "OBJ" end
  end
end
class Foo
  def inspect
    if is_a?(Array) then "x" else "Foo" end
  end
end
class S < String; end
class A < Array; end
a = A.new
a << 1
p S.new("hi")
p [S.new("hi")]
p a
p [a]
p Foo.new
p Object.new
