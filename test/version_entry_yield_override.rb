# A yielding method defined under a condition only the run time decides,
# which a subclass overrides: a call of it with a block on self, where
# self may be either class, runs the version that ran for the class and
# the override for the subclass, as CRuby does, instead of calling the
# name again and recursing until the stack ran out.
$on = ENV["SPINEL_TEST_UNSET_VARIABLE"].nil?
class Zz; def each_val = 0; def pair(a) = 0; end
class Yl
  def each_val = yield(1) if $on
  def pair(a) = yield(a, 2) if $on
  def total = each_val { |x| x + 1 }
  def both = pair(5) { |a, b| a * b }
end
class YlF < Yl
  def each_val = yield(0.5)
  def pair(a) = yield(a, 3)
end
p Yl.new.total, YlF.new.total
p Yl.new.both, YlF.new.both
p [Yl.new, YlF.new].map(&:total)
p [YlF.new, Yl.new].map { |o| o.both }

class Base; def each_val = yield(10); end
class Ys < Base
  if $on
    def each_val = yield(1)
  else
    def each_val = super
  end
  def total = each_val { |x| x + 1 }
end
class YsF < Ys
  def each_val = yield(0.5)
end
p Ys.new.total, YsF.new.total
