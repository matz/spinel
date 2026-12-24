# new with no receiver in a class method that the program gives to a builtin class
class Hash; def self.mk = new; end
class Array; def self.mk(*a) = new(*a) { |i| i * 2 }; end
class String; def self.mk(s) = new(s); end
class Object; def self.mk2 = new; end
p Hash.mk, Array.mk(3), String.mk("a"), Object.mk2.class
class Range; def self.mk(a, b) = new(a, b); end
p Range.mk(1, 2)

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
