# A slot bound from an ivar widened after the fixpoint keeps its Array type
# when a value made from its elements goes on where the pass does not
# follow it: a write's own value (`loc = cur = [a[0]]`, a method that ends
# in `x = [b[0]]`), every parameter of a block one value splats over
# (`each_slice(2) { |x, y| }`, `yield [a[0], a[1]]` to `|x, y|`), and a run
# of the elements a block takes (each_slice's slice, yielded on). Made the
# general Array, the slot's elements read boxed and the Arrays built of them
# re-derive general while the parameters bound from them stay typed: each
# `<< 9.0` was lost, and the yielded slice's C did not compile.
class F
  def initialize = (@buf = Array.new(2, 0.5))
  def foreign(use)
    @other = use && @buf
    @other << "str" if use
  end
  def keep(t) = (t << 9.0; t.size)
  def chain(a)
    loc = cur = [a[0]]
    keep(loc)
    p cur
  end
  def mk(b)
    x = [b[0]]
  end
  def ret_write(a)
    loc = mk(a)
    keep(loc)
    p loc
  end
  def slice2(a)
    a.each_slice(2) { |x, y| loc = [y]; keep(loc); p loc }
  end
  def vis(a) = yield([a[0], a[1]])
  def yield_splat(a)
    vis(a) { |x, y| loc = [y]; keep(loc); p loc }
  end
  def slices(a)
    a.each_slice(2) { |s| yield s }
    nil
  end
  def run(go)
    chain(@buf) if go
    chain([0.5, 2.25])
    ret_write(@buf) if go
    ret_write([0.5])
    slice2(@buf) if go
    slice2([0.5, 2.25])
    yield_splat(@buf) if go
    yield_splat([0.5, 2.25])
    slices(@buf) { |x| p x } if go
    slices([0.5, 2.25]) { |x| p x }
  end
end

f = F.new
f.foreign(false)
f.run(false)
