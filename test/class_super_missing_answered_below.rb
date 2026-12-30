# The same in class methods; a name every class has stays with the builtin.
class K
  def self.j(a, *r) = super
  class << self
    def h(a) = super(a, :x)
  end
end
class S < K
  def self.method_missing(n, *a) = [:smm, n, a]
end
class T < S; end
class R < K
  class << self
    def method_missing(n, *a) = [:rmm, n, a]
  end
end
module E
  def method_missing(n, *a) = [:emm, n, a]
end
class X < K
  extend E
end
def t
  yield
rescue NoMethodError => e
  [e.message, e.name]
end
p t { K.j(1) }, t { S.j(2, 3) }, t { T.j(3) }, t { R.j(4) }, t { X.j(5) }
p t { K.h(1) }, t { S.h(2) }, t { R.h(4) }, t { X.h(5) }
[K, S, R].each { |k| p t { k.j(6) } }

class Top
  def self.method_missing(n, *a) = [:top, n, a]
  def self.const_missing(n) = n == :Zed ? 26 : super
  def self.name = super
end
class A < Top
  def self.blk(a) = super(a) { |x| x }
  def self.opt(a, b = 2, *r, z) = super
end
p A.blk(1), A.opt(1, 9), A.opt(1, 2, 3, 4), A.name, A::Zed
begin
  Top::Yod
rescue NameError => e
  puts e.message
end
