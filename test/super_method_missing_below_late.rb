# A super with no method above it, whose method_missing only classes below have, defined before the call and after.
class K
  def i(a) = super
  def self.c(a) = super
end
class S < K; end
class T < K
  def method_missing(n, *a) = [:t, n, a]
  def self.method_missing(n, *a) = [:tc, n, a]
end
class U < S; end
def t
  yield
rescue NoMethodError => e
  e.message
end
def show
  [K, S, T, U].each { |k| p t { k.new.i(1) }, t { k.c(2) } }
end
show
class S
  def method_missing(n, *a) = [:late, n, a]
  def self.method_missing(n, *a) = [:latec, self, n, a]
end
show
