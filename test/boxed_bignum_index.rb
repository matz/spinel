# spinel: int64
# A Bignum index on a boxed receiver: Integer#[] past every bit is the
# receiver's sign (below bit 0, 0), and an Array, a String or a Symbol
# raises RangeError, as the index is no C long. A Hash looks the key up.
def recv(x) = x
def idx(x) = x
def t(label)
  print label, ": "
  p yield
rescue RangeError => e
  puts "RangeError #{e.message}"
end
big = idx(9223372036854775808)
neg = idx(-9223372036854775809)
t("1") { recv(1)[big] }
t("-2**31") { recv(-2147483648)[big] }
t("2**63") { recv(9223372036854775808)[big] }
t("-2**64") { recv(-18446744073709551616)[big] }
t("5 below") { recv(5)[neg] }
t("-5 below") { recv(-5)[neg] }
t("5[2]") { recv(5)[idx(2)] }
t("[]") { recv([])[big] }
t("[1, 2, 3]") { recv([1, 2, 3])[big] }
t("[1, 2, 3] below") { recv([1, 2, 3])[neg] }
t("[1, 2, 3][1]") { recv([1, 2, 3])[idx(1)] }
t("abc") { recv("abc")[big] }
t(":abc") { recv(:abc)[big] }
t("hash") { recv({ 1 => 2, 9223372036854775808 => 3 })[big] }
