# A call on an object held as its base class takes hot arms for the
# classes that reach it and a cold switch over every other class below the
# base. Many call sites of one method over many subclasses share one cold
# switch, written once as a function of its own: each site writes only its
# hot arms and a call. Every site still runs each class's own method.

class Shape
  def initialize(w) = @w = w
  def area(k) = @w * k
end
class S0 < Shape
  def area(k) = @w * k + 0
end
class S1 < Shape
  def area(k) = @w * k + 1
end
class S2 < Shape
  def area(k) = @w * k + 2
end
class S3 < Shape
  def area(k) = @w * k + 3
end
class S4 < S0
  def area(k) = super + 40
end
class S5 < S1
  def area(k) = super + 50
end
class S6 < S2
  def area(k) = super + 60
end
class S7 < S3
  def area(k) = super + 70
end
class S8 < Shape; end
class S9 < S4
  def area(k) = super + 900
end

# four call sites, each reached by two classes of its own
# @rbs (Integer) -> Shape
def pick_a(i) = i.even? ? S0.new(i) : S5.new(i)
# @rbs (Integer) -> Shape
def pick_b(i) = i.even? ? S1.new(i) : S6.new(i)
# @rbs (Integer) -> Shape
def pick_c(i) = i.even? ? S2.new(i) : S9.new(i)
# @rbs (Integer) -> Shape
def pick_d(i) = i.even? ? S8.new(i) : S7.new(i)

def site_a(i) = pick_a(i).area(2)
def site_b(i) = pick_b(i).area(3)
def site_c(i) = pick_c(i).area(4)
def site_d(i) = pick_d(i).area(5)

4.times { |i| p [site_a(i), site_b(i), site_c(i), site_d(i)] }

# the base's own objects and every subclass, through one array
all = [Shape, S0, S1, S2, S3, S4, S5, S6, S7, S8, S9].each_with_index.map { |k, i| k.new(i) }
p all.map { |s| s.area(1) }
