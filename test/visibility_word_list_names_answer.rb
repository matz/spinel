# spinel: gc-stress
# A visibility word in a class method takes a splat of names or an Array of
# them and answers as CRuby's does; undef_method, remove_method, alias_method
# and a visibility word name the method and the class in their NameError.
class C
  def a = 1; def b = 2; def c = 3; def d = 4; def e = 5
  def self.pv(*n) = private(*n)
  def self.pva(n) = private([n])
  def self.pvb(n, m) = public([n, m])
  def self.pvl(l) = protected(l)
  def self.pvm(l, x) = private(l, x)
  def self.v(n) = private(n)
  def self.al(a, b) = alias_method(a, b)
  def self.rm(n) = remove_method(n)
  def self.um(n) = undef_method(n)
end
ns = [:a, :b, :c, :d, :e]
p C.pv(ns[0], ns[1])
p C.pv(ns[2]), C.pva(ns[3])
o = C.new
p [:a, :b, :c, :d, :e].map { |m| C.private_method_defined?(m) }
p C.pvb(ns[0], ns[1])
l = [ns[4]]
p C.pvl(l).equal?(l), C.protected_method_defined?(:e)
p (C.pvm([:a], :b) rescue [$!.class, $!.message])
p (o.c rescue :priv), o.a
k = :nope
p (C.v(k) rescue [$!.name, $!.receiver, $!.message])
p (C.al(:x, k) rescue [$!.name, $!.receiver, $!.message])
p (C.rm(:zz) rescue [$!.name, $!.receiver, $!.message])
p (C.um(:qq) rescue [$!.name, $!.receiver, $!.message])
p C.rm(:a), (o.a rescue :gone)
