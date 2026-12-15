# A value read back from an Array or a Hash, after its object took a
# singleton class (extend, def obj.m), answers is_a? and its kin as the
# object itself does.
class K
  def b = 1
end
class L < K
end
module M
  def a = 10
end
module Base
  def base_m = :base
end
module Wide
  include Base
  def wide_m = :wide
end

k = K.new
xs = [k, "s", 3]
k.extend(M)
x = xs[0]
p x.is_a?(M), x.kind_of?(M), M === x, x.is_a?(K), x.is_a?(Wide)
p x.instance_of?(K), x.instance_of?(L), x.class
p x.singleton_methods, x.respond_to?(:a), x.respond_to?(:b), x.a
p xs[1].is_a?(M), xs[2].kind_of?(M)
r = case x
    when Wide then :wide
    when M then :m
    else :none
    end
p r

l = L.new
h = { l: l, s: "t" }
l.extend(Wide)
y = h[:l]
p y.is_a?(Wide), y.is_a?(Base), y.kind_of?(K), y.instance_of?(L), y.instance_of?(K)
p y.is_a?(M), y.wide_m, y.base_m

j = K.new
ys = [j, :sym]
def j.own = :own
z = ys[0]
p z.instance_of?(K), z.is_a?(K), z.is_a?(M), z.singleton_methods, z.respond_to?(:own)

o = Object.new
os = [o, 1.5]
def o.own = :o
w = os[0]
p w.is_a?(M), w.instance_of?(Object), w.is_a?(Object), w.own

two = K.new
ts = [two, nil]
two.extend(M)
two.extend(Wide)
v = ts[0]
p v.is_a?(M), v.is_a?(Wide), v.is_a?(Base), v.instance_of?(K), v.singleton_methods.sort

# the methods of the modules an extended module includes or prepends, in
# CRuby's order
module Low
  def who = :low
  def low_only = :low_only
end
module Mid
  def who = :mid
  def mid_only = :mid_only
end
module Front
  def who = [:front, super]
end
module Top
  include Low
  include Mid
  prepend Front
  def who = [:top, super]
end
class Q
  def who = :q
  def low_only = :q_low
end
q = Q.new
qs = [q, 0]
q.extend(Top)
u = qs[0]
p q.who, q.low_only, q.mid_only, u.who, u.is_a?(Low), u.is_a?(Front)
