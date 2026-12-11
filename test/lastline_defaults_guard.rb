# A method whose defaults name $_ runs them in the method, and tells an
# omitted argument by identity: an argument with its own == is not asked,
# and a literal default stays at the call site
class Bad
  def ==(o) = raise("== called")
end
def lit_and_read(a = 1, b = $_) = a
p lit_and_read(:__sp_absent)
p lit_and_read(Bad.new).class
def computed_and_read(a = [1][0], b = $_) = a
p computed_and_read(Bad.new).class
p computed_and_read

# every default runs in the method, in order, however many there are
def many(o = [], a1 = o << 1, a2 = o << 2, a3 = o << 3, a4 = o << 4, a5 = o << 5, a6 = o << 6, a7 = o << 7, a8 = o << 8, a9 = o << 9, a10 = o << 10, a11 = o << 11, a12 = o << 12, a13 = o << 13, a14 = o << 14, a15 = o << 15, a16 = o << 16, a17 = o << 17, a18 = o << 18, a19 = o << 19, a20 = o << 20, a21 = o << 21, a22 = o << 22, a23 = o << 23, a24 = o << 24, a25 = o << 25, a26 = o << 26, a27 = o << 27, a28 = o << 28, a29 = o << 29, a30 = o << 30, a31 = o << 31, a32 = o << 32, a33 = o << 33, a34 = o << 34, a35 = o << 35, a36 = o << 36, a37 = o << 37, a38 = o << 38, a39 = o << 39, a40 = o << 40, a41 = o << 41, a42 = o << 42, a43 = o << 43, a44 = o << 44, a45 = o << 45, a46 = o << 46, a47 = o << 47, a48 = o << 48, a49 = o << 49, a50 = o << 50, a51 = o << 51, a52 = o << 52, a53 = o << 53, a54 = o << 54, a55 = o << 55, a56 = o << 56, a57 = o << 57, a58 = o << 58, a59 = o << 59, a60 = o << 60, a61 = o << 61, a62 = o << 62, a63 = o << 63, a64 = o << 64, a65 = o << 65, a66 = o << 66, a67 = o << 67, a68 = o << 68, a69 = o << 69, a70 = o << 70, a71 = o << 71, a72 = o << 72, a73 = o << 73, a74 = o << 74, a75 = o << 75, a76 = o << 76, a77 = o << 77, a78 = o << 78, a79 = o << 79, a80 = o << 80, a81 = o << 81, a82 = o << 82, a83 = o << 83, a84 = o << 84, a85 = o << 85, a86 = o << 86, a87 = o << 87, a88 = o << 88, a89 = o << 89, a90 = o << 90, a91 = o << 91, a92 = o << 92, a93 = o << 93, a94 = o << 94, a95 = o << 95, a96 = o << 96, a97 = o << 97, a98 = o << 98, a99 = o << 99, a100 = o << 100, a101 = o << 101, a102 = o << 102, a103 = o << 103, a104 = o << 104, a105 = o << 105, a106 = o << 106, a107 = o << 107, a108 = o << 108, a109 = o << 109, a110 = o << 110, a111 = o << 111, a112 = o << 112, a113 = o << 113, a114 = o << 114, a115 = o << 115, a116 = o << 116, a117 = o << 117, a118 = o << 118, a119 = o << 119, a120 = o << 120, a121 = o << 121, z = ($_ = o.size)) = [o.size, o == (1..121).to_a, $_]
p many
