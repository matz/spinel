# A later include's method answers at its own visibility, whatever an
# earlier include's module function of the name had
module Fn
  def f = "fn"
  module_function :f
end
module FnPub
  def f = "fnpub"
  module_function :f
  public :f
end
module Plain
  def f = "plain"
end
module Hidden
  def f = "hidden"
  private :f
end
class A; include Fn; include Plain; end
class B; include Plain; include Fn; def go = f; end
class C; include Fn; include FnPub; end
class D; include FnPub; include Fn; def go = f; end
class E; include Fn; include Plain; private :f; def go = f; end
class F; include FnPub; include Hidden; def go = f; end
class G; include Fn; include Plain; include Fn; end
class H; include Plain; include Fn; include FnPub; end
[A, B, C, D, E, F, G, H].each { |k| p [k, k.new.respond_to?(:f), k.private_method_defined?(:f), k.method_defined?(:f)] }
p A.method_defined?(:f), B.method_defined?(:f), C.method_defined?(:f), D.method_defined?(:f), E.method_defined?(:f)
p A.new.f, B.new.go, C.new.f, D.new.go, E.new.go, F.new.go, G.new.f, H.new.f
begin
  D.new.f
rescue NoMethodError => e
  p e.class
end
