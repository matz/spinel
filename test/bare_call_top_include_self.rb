# A method a top-level `include` brings runs with the caller's self: in an
# instance_eval or instance_exec block on an object of the program's, in a
# class's instance or class method, in a block or a lambda inside them, and
# ahead of the class's method_missing, as CRuby's lookup through Object finds it;
# behind a method of the same name self's own class has. A BasicObject
# subclass's chain does not reach Object: its method_missing answers, or the
# call raises NameError.
module M
  def who = self.class
  def me = self
  def wa(*x) = [self.class, *x]
  def wk(k:) = [self.class, k]
end
include M

class A
  def own = [:own_a, self.class]
end
class D; end
class B
  def g = who
  def self.h = who
  def gm = me.class
  def nest = A.new.instance_eval { D.new.instance_eval { who } }
end
class C < B; end
class E
  def method_missing(name, *args) = :missing
  def g = who
end
module N; def via = who; end
class F; include N; end
class G
  def who = :own
end
class H < G; end
class Z < BasicObject
  def method_missing(n, *a) = [:mm, n]
  def g = who
end
class Y < BasicObject; end

p who
p A.new.instance_eval { who }
p A.new.instance_exec(1) { |x| [who, x] }
p A.new.instance_eval { me }.class
p A.new.instance_eval { me.equal?(self) }
p A.new.instance_eval { wa(*[1, 2]) }
p A.new.instance_eval { wk(k: 3) }
p A.new.instance_eval { [1, 2].map { |i| [3].map { [who, i] } } }
p A.new.instance_eval { proc { who }.call }
p A.new.instance_eval { lambda { who }.call }
p B.new.g, C.new.g, B.h, C.h, B.new.gm, B.new.nest
p E.new.g, E.new.who, E.new.instance_eval { who }, E.new.other
p F.new.via
def tail(o) = o.instance_eval { who }
p tail(A.new), tail(D.new), tail(5)
p [A.new, 1].first.instance_eval { who }
p G.new.instance_eval { who }, H.new.instance_exec(1) { |x| [who, x] }
p G.new.instance_eval { A.new.instance_eval { who } }, A.new.instance_eval { G.new.instance_eval { who } }
p A.new.instance_eval { me }.instance_eval { who }, A.new.instance_eval { me }.instance_eval { own }
[A.new, G.new, 5].each { |o| p o.instance_eval { who } }
p Z.new.g, Z.new.who, Z.new.instance_eval { who }
p((Y.new.instance_eval { who } rescue $!.class), (Y.new.instance_exec(1) { |x| who } rescue $!.class))

# a builtin's subclass's object, as self, stays that builtin's object
class SubS < String
  def tag = :subs
end
class SubH < Hash
  def tag = :subh
end
s = SubS.new("q").instance_eval { me }
p s.tag, s.class, s.size, s + "x"
h = SubH.new.instance_eval { me }
h[:a] = 1
p h.tag, h.class, h.size
