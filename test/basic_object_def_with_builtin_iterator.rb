# Methods the program gives BasicObject, Object, Kernel and the top level, called on boxed values in a program that
# also loads a builtin written in Ruby (each_with_index): BasicObject reaches every value, the others no blank slate.
class Object
  def zork(*a) = [:obj, a]
  def each_zork = yield(1)
end
module Kernel
  def kork = :kernel
end
def tork = :top
class BasicObject
  def bork = :basic
end
class B < BasicObject; end
class B2 < B
  def zork(*a) = [:b2, a]
end
class B3 < B2; end
class M < BasicObject
  def method_missing(n, *a) = [:mm, n, a]
end
def side(x) = (puts "arg #{x}"; x)
vals = [1, "s", nil, B.new, B2.new, B3.new, M.new, BasicObject.new, Object.new]
vals.each_with_index do |v, i|
  print i, " "
  p((begin; v.zork(side(i)); rescue NoMethodError => e; [e.message[0, 60].sub(/#<.*/, ""), e.args, e.name]; end))
  p((begin; v.kork; rescue NoMethodError => e; e.message[0, 40]; end))
  p((begin; v.bork; rescue NoMethodError => e; e.message[0, 40]; end))
  p((begin; v.tork; rescue NoMethodError => e; e.message[0, 40]; end))
  p((begin; v.each_zork { |x| x + 1 }; rescue NoMethodError => e; e.message[0, 40]; end))
end
