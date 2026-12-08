# Float::NAN is the quiet NaN with its sign bit clear, as CRuby's NAN is,
# and a single-precision directive packs any NaN as that one.
def id(x) = x
id([1]); id("s")
%w[G g E e D d F f].each do |f|
  p id([Float::NAN]).pack(id(f))
  p [Float::NAN].pack(f)
  p [-Float::NAN].pack(f) if f == f.downcase && f != "d"
end
p Float::NAN.nan?
p [Float::NAN].pack("G").unpack1("G").nan?
