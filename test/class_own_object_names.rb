# a class's own method of a name every class answers runs on the class
class Money
  attr_reader :n
  def initialize(n) = @n = n
  def self.is_a?(k) = k == Comparable || super
  def self.kind_of?(k) = "kind #{k}"
  def self.instance_of?(*) = :inst
  def self.equal?(o) = o.nil? ? :nil : super
  def self.class = "Money's"
  def self.then = [yield(1), self]
  def self.tap(&b) = b.call(2) + 1
  def self.instance_method(name) = "im #{name}"
  def self.class_variable_get(n) = n.to_s
  def self.const_get(n, *rest) = "const #{n} #{rest}"
  def self.via = [is_a?(Comparable), self.is_a?(String), self.class, self.then { |x| x + 5 }, instance_method(:n), self.instance_method(:z), const_get(:Q), self.const_get(:R, false)]
end
class Euro < Money
  def self.kind_of?(k) = [super, :euro]
end
p Money.is_a?(Comparable), Money.is_a?(Class), Money.is_a?(Integer)
p Money.kind_of?(Object), Money.instance_of?(Class), Money.equal?(nil), Money.equal?(Money)
p Money.class, Money.then { |x| x * 3 }, Money.tap { |x| x * 10 }
p Money.instance_method(:n), Money.class_variable_get(:@@a), Money.const_get(:X), Money.const_get("Y", true)
p Money.via, Euro.via
p Euro.kind_of?(1), Euro.is_a?(Comparable), Euro.class, Euro.instance_method(:n)
p Money.new(1).is_a?(Comparable), Money.new(2).class, Money.new(3).then { |m| m.n }
p String.is_a?(Class), Money.name
class Yields
  def self.yield_self(&b) = b.call("s")
  def self.tap = yield(3)
  def self.then(&b) = instance_exec(4, &b)
  def self.go = [self.tap { |x| x + 1 }, tap { |x| x + 2 }, self.then { |x| [self, x] }, yield_self { |s| s + "!" }]
end
class N < Yields; end
p Yields.go, N.go, N.tap { |x| x.class }, Yields.then { |x| [self, x] }, Yields.yield_self { |x| x }
[Yields, 3].each { |k| p k.itself }
p String.tap { |x| p x }, Integer.then { |x| x.name }
