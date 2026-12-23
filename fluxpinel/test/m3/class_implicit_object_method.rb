# methods of an object called with no receiver on a class, and singleton_method
class App
  def self.app? = eql?(App)
end
p App.eql?(App)
p App.app?
class A2
  def self.q = 1
  p singleton_method(:q).call
end
class A; def self.q = 1; def z = 2; end
class B < A; end
p A.singleton_method(:q).call, (B.singleton_method(:q).call rescue $!.message.sub(/0x\h+/, "")), (A.singleton_method(:zz) rescue [$!.class, $!.message])
o = A.new; def o.s = 3; p o.singleton_method(:s).call, (o.singleton_method(:z) rescue $!.message.sub(/0x\h+/, "")), o.singleton_method(:s).owner == o.singleton_class
module Ex; def ex = 4; end; o.extend(Ex); p (o.singleton_method(:ex).call rescue $!.message.sub(/0x\h+/, ""))
p (1.singleton_method(:to_s) rescue $!.message)

# a class that undefines new has none in its own class methods either
[Integer, Float, Symbol, NilClass, TrueClass, Rational, Complex].each do |k|
  k.singleton_class.class_eval { def mk = new; def mk1 = new(1) }
  [:mk, :mk1].each do |m|
    k.send(m)
  rescue NameError => e
    p e.class, e.message
  end
end

# each builtin class with no new (Binding, Encoding and two more differ before this)
[Complex, Data, FalseClass, Float, Integer, MatchData, Method, NilClass, Process::Status, Rational, Symbol, TrueClass, UnboundMethod].each do |k|
  k.singleton_class.class_eval { def own_new = new }
  k.own_new
rescue NameError => e
  p [k, e.class, e.message]
end
class Point3 < Data.define(:x); def self.unit = new(x: 1); end
p Point3.unit
[Complex, MatchData, Module, Rational].each do |k|
  k.singleton_class.class_eval { def own_allocate = allocate }
  k.own_allocate
rescue NameError => e
  p [k, e.class]
end
