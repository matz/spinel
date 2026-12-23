# A splat of an object whose method_missing answers to_a: a class it holds
# there keeps its class method.
class Own; def self.by_own = :own; end
class Answerer
  def method_missing(n, *a) = n == :to_a ? [1, Own] : super
  def respond_to_missing?(n, priv = false) = n == :to_a || super
end
p [*Answerer.new][1].by_own

class Parents; def self.by_parent = :parent; end
class Base
  def method_missing(n, *a) = n == :to_a ? [1, Parents] : super
  def respond_to_missing?(n, priv = false) = n == :to_a || super
end
class Derived < Base; end
p [*Derived.new][1].by_parent

class Passed; def self.by_argument = :argument; end
class Pair
  def method_missing(n, *a) = n == :to_a ? [1, Passed] : super
  def respond_to_missing?(n, priv = false) = n == :to_a || super
end
def second(a, b) = b
p second(*Pair.new).by_argument
