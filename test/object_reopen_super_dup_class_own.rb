# A class's own dup or clone whose super runs a method of the program copies nothing by Kernel#dup: an object
# with singleton methods, a copy hook of Object's and a hook that yields leave it as it is.
class A
  def dup = 1
  def clone(x) = [:a, x]
end
class B < A
  def dup = super
  def clone(x) = super
end
class Y
  def dup; yield; end
end
class Z < Y
  def dup; super { 5 }; end
end
class Object
  def initialize_copy(o); super; end
end
class H
  def initialize_copy(o); yield if block_given?; end
end
k = A.new
def k.only = 9
p B.new.dup, B.new.clone(2), Z.new.dup
p k.only, H.new.class
