# spinel: int64
# Marshal.dump writes a repeated Float that CRuby keeps as a flonum (one
# object per value) as a link `@` to its first record, as CRuby does, and
# the links of the objects after it count it. It wrote every Float in full.
def d(x) = puts(Marshal.dump(x).unpack1("H*"))
s = +"x"
d [2.5, 2.5]
d [2.5, 3.5, 2.5, -2.5, -2.5]
d [2.5, 2.5, s, s]
d [0.0, 0.0]
d [1.0, 1, 1.0]
d({a: 2.5, b: 2.5})
d({2.5 => 2.5})
d [[2.5], [1.5, 2.5]]
d 2.5..2.5
d [1e300, 1e300]
d [1e300, s, s]
d [1.7272337110188889e-77, 1.7272337110188889e-77]
d [0.0 / 0.0, 0.0 / 0.0]
d [1.0 / 0, 1.0 / 0]
d [2**70, 2**70]
b = 2**70
d [b, b, s, s]
d [2**40, s, s]
p Marshal.load(["04085b096608322e35400649220678063a0645544007"].pack("H*"))
p Marshal.load(Marshal.dump([2.5, 2.5, s, s, {k: 2.5}]))
