# The same, with String's method_missing from an included module.
module Zork
  def method_missing(n, *a) = n == :zork ? "zork_mm:#{self}" : super
end
class String
  include Zork
end
class C
  def method_missing(n, *a) = n == :zork ? :c_mm : super
end
def z(x) = x.zork
p z("abc")
p z(C.new)
def len(x) = x.length
p len("abcd")
p((len(C.new) rescue $!.class))
