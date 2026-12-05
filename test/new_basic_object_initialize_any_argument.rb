# A `new` that runs BasicObject's initialize, of a class with no initialize
# of its own or before its only one is made, raises ArgumentError for any
# argument, whatever its form: a splat's elements and keywords that hold a
# key are counted as the arguments run. A class whose constant also holds
# a method's Data class is that class at run time, and takes its members.
class K; attr_reader :v; end
class Z; end
a = [1, 2]; e = []; h = {}; g = { k: 1 }
p((K.new(*a).v rescue $!.message))
p((K.new(*e).v rescue $!.message))
p((K.new(**h).v rescue $!.message))
p((K.new(**g).v rescue $!.message))
p((K.new(k: 1).v rescue $!.message))
p((K.new(1, k: 1).v rescue $!.message))
p((K.new(*e, **h).v rescue $!.message))
p((K.new(*a, **g).v rescue $!.message))
p((Z.new(*a) rescue $!.message))
p((Z.new(k: 1) rescue $!.message))
p Z.new(**h).class, Z.new(*e).class
class K; def initialize(x) = @v = x; end
p K.new(3).v, K.new(*[4]).v
def mk = Data.define(:a) { def m = :u }
KD = mk
class KD; def m = :p; end
p KD.new(a: 1).m, KD.new(*[1]).m
