# One new name aliased in two classes to different Object methods, `alias
# o to_s` in a Struct subclass and `alias o inspect` in an exception
# class: each class answers its own, also on a value read boxed.
class Box
  def initialize(v) = @v = v
  def v = @v
end
Box.new("emi") if ARGV.size > 99
S = Struct.new(:a)
class T < S; alias o to_s; end
class E < StandardError; alias o inspect; end
p Box.new(T.new(1)).v.o
p Box.new(E.new("bad")).v.o
x = [T.new(2), E.new("x")][ARGV.size]
p x.o
p T.new(3).o, E.new("y").o
