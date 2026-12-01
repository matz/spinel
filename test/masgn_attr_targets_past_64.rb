# A multiple assignment with 66 attribute targets: the targets past the
# 64th get nil from a short Integer Array, as the others do

class O
  attr_accessor :a1, :a2, :a3, :a4, :a5, :a6, :a7, :a8, :a9, :a10, :a11, :a12, :a13, :a14, :a15, :a16, :a17, :a18, :a19, :a20, :a21, :a22, :a23, :a24, :a25, :a26, :a27, :a28, :a29, :a30, :a31, :a32, :a33, :a34, :a35, :a36, :a37, :a38, :a39, :a40, :a41, :a42, :a43, :a44, :a45, :a46, :a47, :a48, :a49, :a50, :a51, :a52, :a53, :a54, :a55, :a56, :a57, :a58, :a59, :a60, :a61, :a62, :a63, :a64, :a65, :a66
end

def show(o)
  p [o.a1, o.a3, o.a4, o.a64, o.a65, o.a66]
end

o = O.new
a = [1, 2, 3]
o.a1, o.a2, o.a3, o.a4, o.a5, o.a6, o.a7, o.a8, o.a9, o.a10, o.a11, o.a12, o.a13, o.a14, o.a15, o.a16, o.a17, o.a18, o.a19, o.a20, o.a21, o.a22, o.a23, o.a24, o.a25, o.a26, o.a27, o.a28, o.a29, o.a30, o.a31, o.a32, o.a33, o.a34, o.a35, o.a36, o.a37, o.a38, o.a39, o.a40, o.a41, o.a42, o.a43, o.a44, o.a45, o.a46, o.a47, o.a48, o.a49, o.a50, o.a51, o.a52, o.a53, o.a54, o.a55, o.a56, o.a57, o.a58, o.a59, o.a60, o.a61, o.a62, o.a63, o.a64, o.a65, o.a66 = a
show(o)

def f = [4, 5, 6]
o = O.new
o.a1, o.a2, o.a3, o.a4, o.a5, o.a6, o.a7, o.a8, o.a9, o.a10, o.a11, o.a12, o.a13, o.a14, o.a15, o.a16, o.a17, o.a18, o.a19, o.a20, o.a21, o.a22, o.a23, o.a24, o.a25, o.a26, o.a27, o.a28, o.a29, o.a30, o.a31, o.a32, o.a33, o.a34, o.a35, o.a36, o.a37, o.a38, o.a39, o.a40, o.a41, o.a42, o.a43, o.a44, o.a45, o.a46, o.a47, o.a48, o.a49, o.a50, o.a51, o.a52, o.a53, o.a54, o.a55, o.a56, o.a57, o.a58, o.a59, o.a60, o.a61, o.a62, o.a63, o.a64, o.a65, o.a66 = f
show(o)

def g(x) = x ? 7 : nil
o = O.new
o.a1, o.a2, o.a3, o.a4, o.a5, o.a6, o.a7, o.a8, o.a9, o.a10, o.a11, o.a12, o.a13, o.a14, o.a15, o.a16, o.a17, o.a18, o.a19, o.a20, o.a21, o.a22, o.a23, o.a24, o.a25, o.a26, o.a27, o.a28, o.a29, o.a30, o.a31, o.a32, o.a33, o.a34, o.a35, o.a36, o.a37, o.a38, o.a39, o.a40, o.a41, o.a42, o.a43, o.a44, o.a45, o.a46, o.a47, o.a48, o.a49, o.a50, o.a51, o.a52, o.a53, o.a54, o.a55, o.a56, o.a57, o.a58, o.a59, o.a60, o.a61, o.a62, o.a63, o.a64, o.a65, o.a66 = g(true), g(true), g(true), g(true), g(true), g(true), g(true), g(true), g(true), g(true), g(true), g(true), g(true), g(true), g(true), g(true), g(true), g(true), g(true), g(true), g(true), g(true), g(true), g(true), g(true), g(true), g(true), g(true), g(true), g(true), g(true), g(true), g(true), g(true), g(true), g(true), g(true), g(true), g(true), g(true), g(true), g(true), g(true), g(true), g(true), g(true), g(true), g(true), g(true), g(true), g(true), g(true), g(true), g(true), g(true), g(true), g(true), g(true), g(true), g(true), g(true), g(true), g(true), g(true), g(false), g(true)
show(o)

# an assignment nested in another's values, inside one that holds an
# element with its nil beside it
xs = [1]
a, *r = xs[2], (b, c = (d, e = 1, 2; 3), 4; 5)
p [a, r, b, c, d, e]
