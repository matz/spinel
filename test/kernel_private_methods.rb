# Kernel#private_methods lists the private methods an object answers, as
# CRuby does (sorted here: the order is not CRuby's). rubygems adds gem and
# gem_original_require to Kernel; they are dropped.
GEMS = [:gem, :gem_original_require]

def topd = 1

module M
  private def mp = 1
end

class C
  def initialize; end
  private def pv = 1
end

class D < C
  include M
  private def dv = 1
  def pu = 1
end

class E
  include Comparable
  def <=>(o) = 0
  private def ep = 1
end

S = Struct.new(:a)

d = D.new
p d.private_methods(false).sort, C.new.private_methods(false).sort, E.new.private_methods(false)
p (d.private_methods - GEMS - Object.new.private_methods).sort
p d.private_methods.include?(:topd), d.private_methods.include?(:puts), d.private_methods.include?(:pu)
p (Object.new.private_methods - GEMS).sort.first(6)
p ("s".private_methods - GEMS).sort == (Object.new.private_methods - GEMS + [:initialize_copy]).uniq.sort
p 1.private_methods.include?(:topd), nil.private_methods.include?(:puts), [].private_methods.include?(:initialize)
p S.new(1).private_methods.include?(:initialize), E.new.private_methods.include?(:ep)

o = C.new
class << o
  private def sm = 1
  def pub = 2
end
p o.private_methods(false).sort, o.public_methods(false).sort, o.methods.include?(:sm)

[C.new, 1, "s", nil, d, :sym, 2.5].each do |v|
  p [v.class, (v.private_methods - GEMS).size == (v.private_methods - GEMS).uniq.size, v.private_methods.include?(:pv)]
end
