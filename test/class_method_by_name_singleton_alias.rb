# `C.method(s)` with the name in a local, of an alias made on the class
# side (`class << self; alias`, singleton_class.alias_method): the Method
# of the aliased class method, from the class and from a subclass.
class C
  def self.a = 1
  class << self; alias b a; end
  def self.c(x) = x * 2
  singleton_class.alias_method :d, :c
end
class E < C
end
s = :b
p C.method(s).name
p C.method(s).call
p E.method(s).call
t = :d
p C.method(t).call(21)
p C.method(t).name
p C.send(s)
u = [:a, :b, :zz][ARGV.size + 2]
begin
  C.method(u)
rescue NameError => e
  p e.message
end
