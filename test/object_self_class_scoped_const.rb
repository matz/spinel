# `self.class::KV` in a method of Object does not reach Object's KV through another class
class Object
  KV = 2
  def u = self.class::KV
  def d = defined?(self.class::KV)
end
class A; KV = 1; end
class B < A; end
class E3; end
class F < Object; end
module M; KV = 3; end
class G; include M; end
[Object.new, A.new, B.new, E3.new, F.new, G.new].each do |o|
  begin
    p o.u
  rescue NameError => e
    p e.message
  end
  p o.d
end

# the NameError names the constant and the class it was looked up on
class Object
  def cx = self.class::NX
end
module Out; class Deep; end; end
[E3.new, Out::Deep.new].each do |o|
  begin
    o.cx
  rescue NameError => e
    p e.name, e.receiver, e.message
  end
end
