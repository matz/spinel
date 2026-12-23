# Hash#slice preserves compare_by_identity on the returned Hash.
class Key
  def ==(o) = true
  def eql?(o) = true
  def hash = 1
end

hi = {}.compare_by_identity
k1 = Key.new
k2 = Key.new
hi[k1] = 1
hi[k2] = 2
hi[:sym] = 3

s0 = hi.slice
p [s0, s0.compare_by_identity?]

sp = hi.slice(*[])
p [sp, sp.compare_by_identity?]

s2 = hi.slice(k1, k2)
p [s2.size, s2[k1], s2[k2], s2[Key.new], s2.compare_by_identity?]

sm = hi.slice(k1, :missing, :sym)
p [sm.size, sm[k1], sm[:sym], sm.compare_by_identity?]

hf = hi.dup.freeze
sf = hf.slice(k1)
p [sf.size, sf[k1], sf.frozen?, sf.compare_by_identity?]

reg = {k1 => 1}
p [reg.slice.compare_by_identity?, reg.slice(k1).compare_by_identity?]

class SubHash < Hash
  def slice(*keys)
    super
  end
end

sub = SubHash.new.compare_by_identity
sub[k1] = 10
sub[k2] = 20
sub0 = sub.slice
sub2 = sub.slice(k1, k2)
p [sub0.class, sub0.compare_by_identity?]
p [sub2.class, sub2.size, sub2[k1], sub2[k2], sub2.compare_by_identity?]
