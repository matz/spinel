# `const_get(:NAME)` and `const_defined?(:NAME, false)` on a class held in a value, of a name more than one class holds
class A
  X = 1
  def x = self.class.const_get(:X)
end
class B
  X = 2
end
class C < A; end
class D < A
  X = "d"
end
class E; end

def get_x(k) = k.const_get(:X)
def own?(k) = k.const_defined?(:X, false)

p get_x(A), get_x(B), get_x(C), get_x(D)
p A.new.x, C.new.x, D.new.x
p own?(A), own?(B), own?(C), own?(D), own?(E)

begin
  get_x(E)
rescue NameError => e
  p e.message
end

# a value which is no class does not have const_get
["a", 1, :s, 1.5, true, [1]].each do |v|
  get_x(v)
rescue NoMethodError => e
  p e.name, e.receiver, e.message
end
p [nil, A][ARGV.size].const_get(:X) rescue p $!.class, $!.message
n = nil
p n.const_get(:X) rescue p $!.message
p [Object.new, A][ARGV.size].const_get(:X) rescue p $!.class
