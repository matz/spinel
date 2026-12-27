# An undef written in a module takes the name from a class that includes the module, past the superclass's method
class A; def wk = :a; def vk(x) = x; def ok = :ok; end
module P
  def wk = :p
  def vk(x) = x
  def only = 1
  undef wk, vk
  undef only
end
class B < A; include P; def try = wk; end
class C < B; end
def t
  yield
rescue NameError => e
  [:nm, e.name]
end
p t { B.new.wk }, t { B.new.vk(1) }, t { C.new.wk }, t { B.new.try }, t { C.new.try }, B.new.ok
p t { B.new.send(:wk) }, t { [B.new, A.new].map(&:wk) }, B.new.respond_to?(:wk), C.method_defined?(:only), A.new.wk
x = [A.new, B.new, C.new]
x.each { |o| p t { o.wk } }
class D < A; include P; end
class D; def wk = :d; end
p D.new.wk
class E < A; end
class E; include P; end
p t { E.new.wk }
class F < B; def wk = :f; end
p F.new.wk, F.new.try
class G < B; def wk = super; end
p t { G.new.wk }
# an include which adds nothing, a superclass having the module, leaves the lookup as it was
module R; def rk = :r; undef rk; end
module S; def rk = :s; end
class H; def rk = :h; end
class I < H; include R; def rk = :i; end
class J < I; include R; end
class K < H; include R; include S; end
class L < K; include R; end
p J.new.rk, J.new.respond_to?(:rk), L.new.rk, L.new.respond_to?(:rk)
# ...and one which runs before the superclass's include does add the module
class M < H; include R; end
class H; include R; end
p t { M.new.rk }, H.new.rk
# the name is gone for a block run on the object, and for a private method
class N < H; def nk = :n; end
module T; private def nk = :t; undef nk; end
class U < N; include T; end
p t { U.new.instance_eval { nk } }, t { U.new.nk }, N.new.nk
