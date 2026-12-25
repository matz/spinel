# A call split for method_missing while its receiver's type was still a
# guess: once the receiver widens, a class that came later keeps its hook.
class Box
  def initialize(v) = @v = v
  def v = @v
end
Box.new("emi") if ARGV.size > 99
module Zork
  def method_missing(n, *a) = n == :zork ? "zork_mm:#{self}" : super
end
class String
  include Zork
end
class C
  def method_missing(n, *a) = n == :zork ? :c_mm : super
end
def z(x) = Box.new(x).v.zork
p z(C.new)
p z(+"s")

class NilClass
  def method_missing(name, *args) = :nil_mm
end
class Pt
  def initialize(x); @x = x; end
  def method_missing(name, *args) = :mm
end
def ob(n)
  return Pt.new(n) if n > 1
end
p [ob(3), "s"][0].zork
p [ob(1), "s"][0].zork
