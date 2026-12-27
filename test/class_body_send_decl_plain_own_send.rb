# An instance send of a plain class, or of BasicObject (behind Kernel's), leaves a
# class body's send(:attr_accessor, ...) as a declaration
class B
  def send(*a) = :b
end
class BasicObject
  def send(*a) = :bo
end
class A
  send(:attr_accessor, :v)
  send(:define_method, :w) { 1 }
end
a = A.new
a.v = 3
p A.method_defined?(:v), a.v, a.w, B.new.send(:x)
