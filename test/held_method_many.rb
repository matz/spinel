# The last method is past the former 64-target limit of both binders.
class Many
  def unused = -1
  def m0 = 0; def m1 = 1; def m2 = 2; def m3 = 3; def m4 = 4
  def m5 = 5; def m6 = 6; def m7 = 7; def m8 = 8; def m9 = 9
  def m10 = 10; def m11 = 11; def m12 = 12; def m13 = 13; def m14 = 14
  def m15 = 15; def m16 = 16; def m17 = 17; def m18 = 18; def m19 = 19
  def m20 = 20; def m21 = 21; def m22 = 22; def m23 = 23; def m24 = 24
  def m25 = 25; def m26 = 26; def m27 = 27; def m28 = 28; def m29 = 29
  def m30 = 30; def m31 = 31; def m32 = 32; def m33 = 33; def m34 = 34
  def m35 = 35; def m36 = 36; def m37 = 37; def m38 = 38; def m39 = 39
  def m40 = 40; def m41 = 41; def m42 = 42; def m43 = 43; def m44 = 44
  def m45 = 45; def m46 = 46; def m47 = 47; def m48 = 48; def m49 = 49
  def m50 = 50; def m51 = 51; def m52 = 52; def m53 = 53; def m54 = 54
  def m55 = 55; def m56 = 56; def m57 = 57; def m58 = 58; def m59 = 59
  def m60 = 60; def m61 = 61; def m62 = 62; def m63 = 63; def m64 = 64
end

methods = [
  Many.instance_method(:m0), Many.instance_method(:m1), Many.instance_method(:m2),
  Many.instance_method(:m3), Many.instance_method(:m4), Many.instance_method(:m5),
  Many.instance_method(:m6), Many.instance_method(:m7), Many.instance_method(:m8),
  Many.instance_method(:m9), Many.instance_method(:m10), Many.instance_method(:m11),
  Many.instance_method(:m12), Many.instance_method(:m13), Many.instance_method(:m14),
  Many.instance_method(:m15), Many.instance_method(:m16), Many.instance_method(:m17),
  Many.instance_method(:m18), Many.instance_method(:m19), Many.instance_method(:m20),
  Many.instance_method(:m21), Many.instance_method(:m22), Many.instance_method(:m23),
  Many.instance_method(:m24), Many.instance_method(:m25), Many.instance_method(:m26),
  Many.instance_method(:m27), Many.instance_method(:m28), Many.instance_method(:m29),
  Many.instance_method(:m30), Many.instance_method(:m31), Many.instance_method(:m32),
  Many.instance_method(:m33), Many.instance_method(:m34), Many.instance_method(:m35),
  Many.instance_method(:m36), Many.instance_method(:m37), Many.instance_method(:m38),
  Many.instance_method(:m39), Many.instance_method(:m40), Many.instance_method(:m41),
  Many.instance_method(:m42), Many.instance_method(:m43), Many.instance_method(:m44),
  Many.instance_method(:m45), Many.instance_method(:m46), Many.instance_method(:m47),
  Many.instance_method(:m48), Many.instance_method(:m49), Many.instance_method(:m50),
  Many.instance_method(:m51), Many.instance_method(:m52), Many.instance_method(:m53),
  Many.instance_method(:m54), Many.instance_method(:m55), Many.instance_method(:m56),
  Many.instance_method(:m57), Many.instance_method(:m58), Many.instance_method(:m59),
  Many.instance_method(:m60), Many.instance_method(:m61), Many.instance_method(:m62),
  Many.instance_method(:m63), Many.instance_method(:m64),
  nil
]
last = methods[64]
p last.bind_call(Many.new)
p last.bind(Many.new).call

# An unreachable capture has no C function for either binder to name.
def never_called = Many.instance_method(:unused)
