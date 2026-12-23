# A yielding method whose &blk only a block run in place reads has no proc form written; a splice of it past the
# rename budget (its own locals, or the nested splices') must splice anyway rather than call the clone.
class W
  def initialize(xs) = @xs = xs
  def inner(k, &blk)
    b0 = k * 0
    b1 = k * 1
    b2 = k * 2
    b3 = k * 3
    b4 = k * 4
    b5 = k * 5
    b6 = k * 6
    b7 = k * 7
    b8 = k * 8
    b9 = k * 9
    b10 = k * 10
    b11 = k * 11
    b12 = k * 12
    b13 = k * 13
    b14 = k * 14
    b15 = k * 15
    b16 = k * 16
    b17 = k * 17
    b18 = k * 18
    b19 = k * 19
    b20 = k * 20
    b21 = k * 21
    b22 = k * 22
    b23 = k * 23
    b24 = k * 24
    b25 = k * 25
    b26 = k * 26
    b27 = k * 27
    b28 = k * 28
    b29 = k * 29
    b30 = k * 30
    b31 = k * 31
    b32 = k * 32
    b33 = k * 33
    b34 = k * 34
    b35 = k * 35
    b36 = k * 36
    b37 = k * 37
    b38 = k * 38
    b39 = k * 39
    b40 = k * 40
    b41 = k * 41
    b42 = k * 42
    b43 = k * 43
    b44 = k * 44
    b45 = k * 45
    b46 = k * 46
    b47 = k * 47
    b48 = k * 48
    b49 = k * 49
    b50 = k * 50
    b51 = k * 51
    b52 = k * 52
    b53 = k * 53
    b54 = k * 54
    b55 = k * 55
    b56 = k * 56
    b57 = k * 57
    b58 = k * 58
    b59 = k * 59
    b60 = k * 60
    b61 = k * 61
    b62 = k * 62
    b63 = k * 63
    b64 = k * 64
    b65 = k * 65
    b66 = k * 66
    b67 = k * 67
    b68 = k * 68
    b69 = k * 69
    yield k if k < 0
    @xs.each { |x| blk.call(x * k) }
    b0 + b1 + b2 + b3 + b4 + b5 + b6 + b7 + b8 + b9 + b10 + b11 + b12 + b13 + b14 + b15 + b16 + b17 + b18 + b19 + b20 + b21 + b22 + b23 + b24 + b25 + b26 + b27 + b28 + b29 + b30 + b31 + b32 + b33 + b34 + b35 + b36 + b37 + b38 + b39 + b40 + b41 + b42 + b43 + b44 + b45 + b46 + b47 + b48 + b49 + b50 + b51 + b52 + b53 + b54 + b55 + b56 + b57 + b58 + b59 + b60 + b61 + b62 + b63 + b64 + b65 + b66 + b67 + b68 + b69
  end
  def outer(k)
    a0 = k + 0
    a1 = k + 1
    a2 = k + 2
    a3 = k + 3
    a4 = k + 4
    a5 = k + 5
    a6 = k + 6
    a7 = k + 7
    a8 = k + 8
    a9 = k + 9
    a10 = k + 10
    a11 = k + 11
    a12 = k + 12
    a13 = k + 13
    a14 = k + 14
    a15 = k + 15
    a16 = k + 16
    a17 = k + 17
    a18 = k + 18
    a19 = k + 19
    a20 = k + 20
    a21 = k + 21
    a22 = k + 22
    a23 = k + 23
    a24 = k + 24
    a25 = k + 25
    a26 = k + 26
    a27 = k + 27
    a28 = k + 28
    a29 = k + 29
    a30 = k + 30
    a31 = k + 31
    a32 = k + 32
    a33 = k + 33
    a34 = k + 34
    a35 = k + 35
    a36 = k + 36
    a37 = k + 37
    a38 = k + 38
    a39 = k + 39
    a40 = k + 40
    a41 = k + 41
    a42 = k + 42
    a43 = k + 43
    a44 = k + 44
    a45 = k + 45
    a46 = k + 46
    a47 = k + 47
    a48 = k + 48
    a49 = k + 49
    a50 = k + 50
    a51 = k + 51
    a52 = k + 52
    a53 = k + 53
    a54 = k + 54
    a55 = k + 55
    a56 = k + 56
    a57 = k + 57
    a58 = k + 58
    a59 = k + 59
    a60 = k + 60
    a61 = k + 61
    a62 = k + 62
    a63 = k + 63
    a64 = k + 64
    a65 = k + 65
    a66 = k + 66
    a67 = k + 67
    a68 = k + 68
    a69 = k + 69
    yield k
    r = inner(k) { |v| p v }
    r + a0 + a1 + a2 + a3 + a4 + a5 + a6 + a7 + a8 + a9 + a10 + a11 + a12 + a13 + a14 + a15 + a16 + a17 + a18 + a19 + a20 + a21 + a22 + a23 + a24 + a25 + a26 + a27 + a28 + a29 + a30 + a31 + a32 + a33 + a34 + a35 + a36 + a37 + a38 + a39 + a40 + a41 + a42 + a43 + a44 + a45 + a46 + a47 + a48 + a49 + a50 + a51 + a52 + a53 + a54 + a55 + a56 + a57 + a58 + a59 + a60 + a61 + a62 + a63 + a64 + a65 + a66 + a67 + a68 + a69
  end
end
w = W.new([1, 2])
p(w.outer(1) { |v| p [:o, v] })
