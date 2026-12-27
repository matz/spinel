# What an argument holds goes into the receiver, or into the builtin's answer,
# where the receiver's class is not shown: an object of another class put there
# that way answers with its own method.

class AtA
  def v = :a
end
class AtB
  def v = :b
end
def grow(a, o) = a.concat(o)
def grow_each(a, o) = o.each { |x| a << x }
AtSt = Struct.new(:x, :y)
AtDa = Data.define(:x, :y)
class AtH; attr_reader :l; def initialize = @l = [AtA.new]; def grow(o) = @l.concat(o); def held = @l; end
class AtL < Array; def grow(o) = concat(o); end
class AtM < Array; def concat(o) = super(o); end
class AtP; def initialize(t) = @t = t; def method_missing(m, *a, &k) = @t.__send__(m, *a, &k); def respond_to_missing?(*) = true; end
require "delegate"
# (nothing shows the class of a value read back)
$unknown = Marshal.load(Marshal.dump(3))

def t_concat
  b = [AtB.new]
  kept = [AtA.new, AtA.new]
  r = $unknown
  r = kept if ARGV.empty?
  r.concat(b)
  p r.last.v, kept.last.v
end
t_concat
def t_concat2
  b = [AtB.new]
  kept = [AtA.new, AtA.new]
  r = $unknown
  r = kept if ARGV.empty?
  r.concat([AtA.new], b)
  p r.last.v, kept.last.v
end
t_concat2
def t_replace
  b = [AtB.new]
  kept = [AtA.new, AtA.new]
  r = $unknown
  r = kept if ARGV.empty?
  r.replace(b)
  p r.last.v, kept.last.v
end
t_replace
def t_push_splat
  b = [AtB.new]
  kept = [AtA.new, AtA.new]
  r = $unknown
  r = kept if ARGV.empty?
  r.push(*b)
  p r.last.v, kept.last.v
end
t_push_splat
def t_append_splat
  b = [AtB.new]
  kept = [AtA.new, AtA.new]
  r = $unknown
  r = kept if ARGV.empty?
  r.append(*b)
  p r.last.v, kept.last.v
end
t_append_splat
def t_unshift_splat
  b = [AtB.new]
  kept = [AtA.new, AtA.new]
  r = $unknown
  r = kept if ARGV.empty?
  r.unshift(*b)
  p r.first.v, kept.first.v
end
t_unshift_splat
def t_prepend_splat
  b = [AtB.new]
  kept = [AtA.new, AtA.new]
  r = $unknown
  r = kept if ARGV.empty?
  r.prepend(*b)
  p r.first.v, kept.first.v
end
t_prepend_splat
def t_insert_splat
  b = [AtB.new]
  kept = [AtA.new, AtA.new]
  r = $unknown
  r = kept if ARGV.empty?
  r.insert(1, *b)
  p r[1].v, kept[1].v
end
t_insert_splat
def t_insert_neg
  b = [AtB.new]
  kept = [AtA.new, AtA.new]
  r = $unknown
  r = kept if ARGV.empty?
  r.insert(-1, *b)
  p r.last.v, kept.last.v
end
t_insert_neg
def t_aset_range
  b = [AtB.new]
  kept = [AtA.new, AtA.new]
  r = $unknown
  r = kept if ARGV.empty?
  r[0..0] = b
  p r[0].v, kept[0].v
end
t_aset_range
def t_aset_len
  b = [AtB.new]
  kept = [AtA.new, AtA.new]
  r = $unknown
  r = kept if ARGV.empty?
  r[0, 1] = b
  p r[0].v, kept[0].v
end
t_aset_len
def t_fill
  b = [AtB.new]
  kept = [AtA.new, AtA.new]
  r = $unknown
  r = kept if ARGV.empty?
  r.fill(b[0])
  p r[0].v, kept[0].v
end
t_fill
def t_plus
  b = [AtB.new]
  kept = [AtA.new, AtA.new]
  r = $unknown
  r = kept if ARGV.empty?
  r = r + b
  p r.last.v
end
t_plus
def t_plus_eq
  b = [AtB.new]
  kept = [AtA.new, AtA.new]
  r = $unknown
  r = kept if ARGV.empty?
  r += b
  p r.last.v
end
t_plus_eq
def t_or
  b = [AtB.new]
  kept = [AtA.new, AtA.new]
  r = $unknown
  r = kept if ARGV.empty?
  r = r | b
  p r.last.v
end
t_or
def t_union
  b = [AtB.new]
  kept = [AtA.new, AtA.new]
  r = $unknown
  r = kept if ARGV.empty?
  r = r.union(b)
  p r.last.v
end
t_union
def t_zip
  b = [AtB.new]
  kept = [AtA.new, AtA.new]
  r = $unknown
  r = kept if ARGV.empty?
  r = r.zip(b)[0]
  p r.last.v
end
t_zip
def t_product
  b = [AtB.new]
  kept = [AtA.new, AtA.new]
  r = $unknown
  r = kept if ARGV.empty?
  r = r.product(b)[0]
  p r.last.v
end
t_product
def t_flat_map
  b = [AtB.new]
  kept = [AtA.new, AtA.new]
  r = $unknown
  r = kept if ARGV.empty?
  r = r.flat_map { |x| [x, *b] }
  p r.last.v
end
t_flat_map
def t_user_fn
  b = [AtB.new]
  kept = [AtA.new, AtA.new]
  r = $unknown
  r = kept if ARGV.empty?
  grow(r, b)
  p r.last.v, kept.last.v
end
t_user_fn
def t_user_each
  b = [AtB.new]
  kept = [AtA.new, AtA.new]
  r = $unknown
  r = kept if ARGV.empty?
  grow_each(r, b)
  p r.last.v, kept.last.v
end
t_user_each
def t_each_push
  b = [AtB.new]
  kept = [AtA.new, AtA.new]
  r = $unknown
  r = kept if ARGV.empty?
  b.each { |x| r << x }
  p r.last.v, kept.last.v
end
t_each_push
def t_tap
  b = [AtB.new]
  kept = [AtA.new, AtA.new]
  r = $unknown
  r = kept if ARGV.empty?
  r.tap { |q| q.concat(b) }
  p r.last.v, kept.last.v
end
t_tap
def t_then
  b = [AtB.new]
  kept = [AtA.new, AtA.new]
  r = $unknown
  r = kept if ARGV.empty?
  r.then { |q| q.concat(b) }
  p r.last.v, kept.last.v
end
t_then
def t_inject
  b = [AtB.new]
  kept = [AtA.new, AtA.new]
  r = $unknown
  r = kept if ARGV.empty?
  b.inject(r) { |m, x| m << x }
  p r.last.v, kept.last.v
end
t_inject
def t_reduce_plus
  b = [AtB.new]
  kept = [AtA.new, AtA.new]
  r = $unknown
  r = kept if ARGV.empty?
  r = [r, b].reduce(:+)
  p r.last.v
end
t_reduce_plus
def t_ewo
  b = [AtB.new]
  kept = [AtA.new, AtA.new]
  r = $unknown
  r = kept if ARGV.empty?
  b.each_with_object(r) { |x, m| m << x }
  p r.last.v, kept.last.v
end
t_ewo
def t_sort_by
  b = [AtB.new]
  kept = [AtA.new, AtA.new]
  r = $unknown
  r = kept if ARGV.empty?
  r.concat(b).sort_by! { |x| x.v }
  p r.last.v, kept.last.v
end
t_sort_by
def t_slice
  b = [AtB.new]
  kept = [AtA.new, AtA.new]
  r = $unknown
  r = kept if ARGV.empty?
  r.concat(b).slice!(0)
  p r.last.v
end
t_slice
def t_safe
  b = [AtB.new]
  kept = [AtA.new, AtA.new]
  r = $unknown
  r = kept if ARGV.empty?
  r&.concat(b)
  p r.last.v, kept.last.v
end
t_safe
def t_dup
  b = [AtB.new]
  kept = [AtA.new, AtA.new]
  r = $unknown
  r = kept if ARGV.empty?
  r = r.dup.concat(b)
  p r.last.v
end
t_dup
def t_h_merge_bang
  o = { z: AtB.new }
  kept = { k: AtA.new }
  h = $unknown
  h = kept if ARGV.empty?
  h.merge!(o)
  p h[:z].v, kept[:z].v
end
t_h_merge_bang
def t_h_update
  o = { z: AtB.new }
  kept = { k: AtA.new }
  h = $unknown
  h = kept if ARGV.empty?
  h.update(o)
  p h[:z].v, kept[:z].v
end
t_h_update
def t_h_merge
  o = { z: AtB.new }
  kept = { k: AtA.new }
  h = $unknown
  h = kept if ARGV.empty?
  h = h.merge(o)
  p h[:z].v
end
t_h_merge
def t_h_replace
  o = { z: AtB.new }
  kept = { k: AtA.new }
  h = $unknown
  h = kept if ARGV.empty?
  h.replace(o)
  p h[:z].v, kept[:z].v
end
t_h_replace
def t_h_store
  o = { z: AtB.new }
  kept = { k: AtA.new }
  h = $unknown
  h = kept if ARGV.empty?
  h.store(:z, o[:z])
  p h[:z].v, kept[:z].v
end
t_h_store
def t_h_merge_blk
  o = { z: AtB.new }
  kept = { k: AtA.new }
  h = $unknown
  h = kept if ARGV.empty?
  h.merge!({ k: o[:z] }) { |_, a, b| b }
  p h[:k].v, kept[:k].v
end
t_h_merge_blk
def t_h_update_two
  o = { z: AtB.new }
  kept = { k: AtA.new }
  h = $unknown
  h = kept if ARGV.empty?
  h.update({ q: AtA.new }, o)
  p h[:z].v, kept[:z].v
end
t_h_update_two
def t_h_splat
  o = { z: AtB.new }
  kept = { k: AtA.new }
  h = $unknown
  h = kept if ARGV.empty?
  h = { **h, **o }
  p h[:z].v
end
t_h_splat
def t_h_default
  o = { z: AtB.new }
  kept = { k: AtA.new }
  h = $unknown
  h = kept if ARGV.empty?
  h.default = o[:z]
  p h[:zz].v, kept[:zz].v
end
t_h_default
def t_h_each
  o = { z: AtB.new }
  kept = { k: AtA.new }
  h = $unknown
  h = kept if ARGV.empty?
  o.each { |k, v| h[k] = v }
  p h[:z].v, kept[:z].v
end
t_h_each
def t_h_to_h
  o = { z: AtB.new }
  kept = { k: AtA.new }
  h = $unknown
  h = kept if ARGV.empty?
  h = h.to_a.concat(o.to_a).to_h
  p h[:z].v
end
t_h_to_h
def t_set_merge
  b = [AtB.new]
  kept = Set[AtA.new]
  s = $unknown
  s = kept if ARGV.empty?
  s.merge(b)
  r = s.to_a
  p r.last.v
end
t_set_merge
def t_set_add
  b = [AtB.new]
  kept = Set[AtA.new]
  s = $unknown
  s = kept if ARGV.empty?
  s.add(b[0])
  r = s.to_a
  p r.last.v
end
t_set_add
def t_set_or
  b = [AtB.new]
  kept = Set[AtA.new]
  s = $unknown
  s = kept if ARGV.empty?
  r = (s | b).to_a
  p r.last.v
end
t_set_or
def t_set_replace
  b = [AtB.new]
  kept = Set[AtA.new]
  s = $unknown
  s = kept if ARGV.empty?
  s.replace(b)
  r = s.to_a
  p r.last.v
end
t_set_replace
def t_struct
  b = [AtB.new]
  kept = AtSt.new(*[AtA.new, *b])
  s = $unknown
  s = kept if ARGV.empty?
  r = s.to_a
  p r.last.v
end
t_struct
def t_struct_cls
  b = [AtB.new]
  kept = AtSt
  k = $unknown
  k = kept if ARGV.empty?
  r = k.new(*[AtA.new, *b])
  p r.y.v
end
t_struct_cls
def t_struct_aset
  b = [AtB.new]
  kept = AtSt.new(AtA.new)
  s = $unknown
  s = kept if ARGV.empty?
  s[:y] = b[0]
  p s.y.v, kept.y.v
end
t_struct_aset
def t_data_cls
  b = [AtB.new]
  kept = AtDa
  k = $unknown
  k = kept if ARGV.empty?
  r = k.new(*[AtA.new, *b])
  p r.y.v
end
t_data_cls
def t_ivs
  b = [AtB.new]
  kept = AtH.new
  o = $unknown
  o = kept if ARGV.empty?
  o.instance_variable_set(:@l, b)
  p o.l.last.v, kept.l.last.v
end
t_ivs
def t_ivs_dyn
  b = [AtB.new]
  kept = AtH.new
  o = $unknown
  o = kept if ARGV.empty?
  o.instance_variable_set(%w[@l @m][ARGV.size], b)
  p o.l.last.v, kept.l.last.v
end
t_ivs_dyn
def t_meth_in
  b = [AtB.new]
  kept = AtH.new
  o = $unknown
  o = kept if ARGV.empty?
  o.grow(b)
  p o.l.last.v, kept.l.last.v
end
t_meth_in
def t_meth_ret
  b = [AtB.new]
  kept = AtH.new
  o = $unknown
  o = kept if ARGV.empty?
  o.held.concat(b)
  p o.l.last.v, kept.l.last.v
end
t_meth_ret
def t_arysub
  b = [AtB.new]
  kept = AtL.new([AtA.new])
  l = $unknown
  l = kept if ARGV.empty?
  l.grow(b)
  p l.last.v, kept.last.v
end
t_arysub
def t_arysub_super
  b = [AtB.new]
  kept = AtM.new([AtA.new])
  l = $unknown
  l = kept if ARGV.empty?
  l.concat(b)
  p l.last.v, kept.last.v
end
t_arysub_super
def t_mm_fwd
  b = [AtB.new]
  q = [AtA.new]
  pr = $unknown
  pr = AtP.new(q) if ARGV.empty?
  pr.concat(b)
  p q.last.v
end
t_mm_fwd
def t_delegate
  b = [AtB.new]
  q = [AtA.new]
  pr = $unknown
  pr = SimpleDelegator.new(q) if ARGV.empty?
  pr.concat(b)
  p q.last.v
end
t_delegate
def t_deque
  b = [AtB.new]
  kept = Queue.new
  q = $unknown
  q = kept if ARGV.empty?
  q << b
  r = q.pop
  p r.last.v
end
t_deque
