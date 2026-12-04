# A class of the program with an instance method named class_eval or
# class_exec is no class's class_eval: a class constant's call is still
# Module's, which runs its block with the class as self.
class A
  def self.z = @z
end
A.class_eval { @z = 7 }
p A.z

class X
  def self.x = @x
end
p X.class_exec(5) { |a| @x = a * 2 }
p X.x

class C
  def self.mk(f) = (C.class_eval { def zz = :zz } if f)
end
C.mk(false)
p((C.new.zz rescue $!.class))
C.mk(true)
p C.new.zz

class Generator
  def class_eval = Object.new
  def class_exec(a) = Object.new
end
