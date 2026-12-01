# A bare call of a top-level def that a subclass overrides is a dispatch on
# self. Its arguments hold another such dispatch: each writes its arms on its
# own self, the nested one's override arm taking self as its class, not boxed.
def pv(*a) = [:top, a]
def ry = yield(1)

class I
  def w = pv(pv)
  def x = pv(1, pv(pv))
  def y = [pv, pv(pv)]
  def z = ry { |v| pv(v, pv) }
end

class L < I
  def pv(*a) = [:sub, a]
end

p [I.new, L.new].map { |o| o.w }
p [I.new, L.new].map { |o| o.x }
p [I.new, L.new].map { |o| o.y }
p [I.new, L.new].map { |o| o.z }
