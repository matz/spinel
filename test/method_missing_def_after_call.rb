# A method_missing defined after a call answers no call made before its def.
def t
  yield
rescue NoMethodError => e
  e.message
end

# the instance side: a call in a block, in a method's body and through a value of several classes
class I; end
class J; end
def inst = I.new.zork(1)
def any(x) = x.zork(1)
p t { I.new.zork(1) }, t { inst }, t { any(I.new) }, t { any(J.new) }
class I
  def method_missing(n, *a) = [:late, n, a]
end
p t { I.new.zork(1) }, t { inst }, t { any(I.new) }, t { any(J.new) }

# the class side: a constant, a value of several classes and a subclass
class A; end
class B
  def self.method_missing(n, *a) = [:b, n, a]
end
class C < A; end
module M; end
def side = A.blorp(2)
def ask(x) = t { x.blorp(1, k: 2) }
def all = [A, B, C, M, A.new, 5, nil].map { |x| ask(x) }
p t { A.blorp(1) }, t { side }, all
class A
  def self.method_missing(n, *a, **k) = [:a, self, n, a, k]
end
p t { A.blorp(1) }, t { side }, all
module M
  def self.method_missing(n, *a, **k) = [:m, n, a, k]
end
p t { M.blorp(1) }, all

# a super with no method above it
class S
  def i(a, b = 2) = super
  def j(*a, &b) = super(*a, 9, &b)
  def self.k(a) = super
end
def sup = [t { S.new.i(1) }, t { S.new.j(1, 2) { 3 } }, t { S.k(4) }]
p sup
class S
  def method_missing(n, *a, &b) = [:late, n, a, b&.call]
  def self.method_missing(n, *a) = [:side, n, a]
end
p sup
