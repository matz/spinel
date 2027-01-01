# A clone of an instance of a String, Time, Range, Array or Hash subclass is
# frozen after its initialize_clone has run, so the hook can write the copy,
# and clone(freeze: false) of a boxed one runs initialize_clone too.
def show(k) = p([k.mk, k.frozen?])
class MyString < String
  attr_reader :mk
  def initialize_clone(o, freeze: nil)
    super
    @mk = (@mk || 0) + 1
  end
end
sv = MyString.new("ab")
show(sv.clone)
show(sv.clone(freeze: true))
show(sv.clone(freeze: false))
sx = [sv, 1]
show(sx[0].clone)
show(sx[0].clone(freeze: true))
show(sx[0].clone(freeze: false))
sv.freeze
show(sv.clone)
show(sv.clone(freeze: true))
show(sv.clone(freeze: false))
show(sv.dup)
show(sx[0].clone)
show(sx[0].clone(freeze: true))
show(sx[0].clone(freeze: false))
show(sx[0].dup)
class MyTime < Time
  attr_reader :mk
  def initialize_clone(o, freeze: nil)
    super
    @mk = (@mk || 0) + 1
  end
end
tv = MyTime.new(2026, 1, 1, 0, 0, 0, "+00:00")
show(tv.clone)
show(tv.clone(freeze: true))
show(tv.clone(freeze: false))
tx = [tv, 1]
show(tx[0].clone)
show(tx[0].clone(freeze: true))
show(tx[0].clone(freeze: false))
tv.freeze
show(tv.clone)
show(tv.clone(freeze: true))
show(tv.clone(freeze: false))
show(tv.dup)
show(tx[0].clone)
show(tx[0].clone(freeze: true))
show(tx[0].clone(freeze: false))
show(tx[0].dup)
class MyRange < Range
  attr_reader :mk
  def initialize_clone(o, freeze: nil)
    super
    @mk = (@mk || 0) + 1
  end
end
rv = MyRange.new(1, 3)
show(rv.clone)
show(rv.clone(freeze: true))
show(rv.clone(freeze: false))
rx = [rv, 1]
show(rx[0].clone)
show(rx[0].clone(freeze: true))
show(rx[0].clone(freeze: false))
rv.freeze
show(rv.clone)
show(rv.clone(freeze: true))
show(rv.clone(freeze: false))
show(rv.dup)
show(rx[0].clone)
show(rx[0].clone(freeze: true))
show(rx[0].clone(freeze: false))
show(rx[0].dup)
class MyArray < Array
  attr_reader :mk
  def initialize_clone(o, freeze: nil)
    super
    @mk = (@mk || 0) + 1
  end
end
av = MyArray.new([1])
show(av.clone)
show(av.clone(freeze: true))
show(av.clone(freeze: false))
ax = [av, 1]
show(ax[0].clone)
show(ax[0].clone(freeze: true))
show(ax[0].clone(freeze: false))
av.freeze
show(av.clone)
show(av.clone(freeze: true))
show(av.clone(freeze: false))
show(av.dup)
show(ax[0].clone)
show(ax[0].clone(freeze: true))
show(ax[0].clone(freeze: false))
show(ax[0].dup)
class MyHash < Hash
  attr_reader :mk
  def initialize_clone(o, freeze: nil)
    super
    @mk = (@mk || 0) + 1
  end
end
hv = MyHash.new
show(hv.clone)
show(hv.clone(freeze: true))
show(hv.clone(freeze: false))
hx = [hv, 1]
show(hx[0].clone)
show(hx[0].clone(freeze: true))
show(hx[0].clone(freeze: false))
hv.freeze
show(hv.clone)
show(hv.clone(freeze: true))
show(hv.clone(freeze: false))
show(hv.dup)
show(hx[0].clone)
show(hx[0].clone(freeze: true))
show(hx[0].clone(freeze: false))
show(hx[0].dup)
