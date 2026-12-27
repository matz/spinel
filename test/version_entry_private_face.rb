# A call that enforces visibility of a private method defined under a run-time
# condition: CRuby raises "undefined method" before the def runs and "private
# method ... called" after, on an open history (a second def of the name in
# another class), a lone conditional def, a module's def on an includer's
# object and on the module itself under `extend self`, a class method, and a
# public_send, with a block, keywords and a value that may be nil, and at a
# count the method does not take (CRuby finds the method before it counts the
# arguments); a call from inside the class runs the method, and a public_send
# of method_missing itself raises for the name it passes.
def t
  p yield
rescue NoMethodError => e
  p e.message
end

$on = ENV["SPINEL_TEST_UNSET_VARIABLE"].nil?
class Z; def f = :z; end
class K
  def g = self.f
  def run = each_twice { |v| p v }
end
module M; end
class A; include M; end
module E; extend self; end
class D; include E; end
class B < A; end
class C; end
class H
  def method_missing(n, *a) = [:hmm, n, a] if $on
end
class L; end

k = K.new
2.times do
  x = $on ? k : nil
  t { k.f }
  t { k.public_send(:f) }
  t { k.each_twice { |v| p v } }
  t { k.kw(1, k: 2) }
  t { B.new.h }
  t { C.mk }
  t { Z.new.f }
  t { x.f }
  t { H.new.public_send(:method_missing, :r) }
  t { E.e }
  t { D.new.e }
  t { [D.new, nil][$on ? 0 : 1].e }
  t { k.f(1) }
  t { L.new.l }
  t { L.new.public_send(:l, 1, 2) }
  t { E.e(1) }
  t { D.new.e(1, 2) }
  class K
    private def f = :f if $on
    if $on
      private def each_twice = (yield 1; yield 2)
      private def kw(x, k: 0) = [x, k]
    end
  end
  module M
    private def h = :h if $on
  end
  module E
    private def e = :e if $on
  end
  class L
    private def l(a) = [:l, a] if $on
  end
  class C
    class << self
      private def mk = :mk if $on
    end
  end
end
t { k.g }
t { k.run }
t { k&.f }
t { k.send(:f) }
