# Embedded NULs in both the haystack and the needle.
s = "é\0xé\0x"
p s.index("\0")
p s.rindex("\0x")
p s.byteindex("\0")
p s.byterindex("\0x")
p s.byterindex("\0x", 6)
p s.rpartition("\0x")
p s.split("\0")

# The offset caps the start of the match, even if the match ends past it.
p s.rindex("é\0", 3)
p s.rindex("é\0", -3)
p s.rindex("é\0", -4)
p s.rindex("é\0", 0)
p s.rindex("é\0", 20)
p s.rindex("é\0", -7)
p "abc".rindex("bc", 1)
p "abc".rindex("bc", 0)

p "aaaa".rindex("aa")
p "aaaa".rindex("aa", 1)
p "aaaa".byterindex("aa", -3)
p "aaaa".rpartition("aa")
p "é".rindex("éé")
p "é".byterindex("éé", 0)
p "é".rpartition("éé")

p s.rindex("")
p s.rindex("", -2)
p s.byterindex("", 20)
p s.rpartition("")
p s.rpartition("xé")

# Forward 1-byte search across the 16-byte prefix boundary (including NUL).
p ("a" * 15).index("b")
p ("a" * 16).index("b")
p ("a" * 17).index("b")
p ("a" * 15 + "b").index("b")
p ("a" * 16 + "b").index("b")
p ("a" * 17 + "b").index("b")
p ("a" * 15 + "\0" + "b").index("\0")
p ("a" * 16 + "\0" + "b").index("\0")

# Multi-byte search with repeated first bytes and end-of-limit mismatches.
p "aaaaaab".index("aab")
p "aaaaaa".index("aab")
p "ab".index("ac")
p "xab".index("ac")
