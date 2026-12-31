# A freshly retagged String checks the replacement before scanning its bytes.
# The same valid String can skip the check after validation.
def try_scrub(s, replacement)
  p s.scrub(replacement).bytes
rescue ArgumentError, Encoding::CompatibilityError => e
  p e.class.name
end

["610062", "c3a9", "f09f9982", "80", ""].each do |hex|
  s = [hex].pack("H*").force_encoding("UTF-8")
  try_scrub(s, "é".b)
  try_scrub(s, "\xff".b)
  try_scrub(s, "\x80")
  try_scrub(s.dup, "\x80")
  p s.valid_encoding?
  try_scrub(s, "é".b)
end
try_scrub("é", "é".b)
try_scrub("é".b, "\x80")
try_scrub("a".b.force_encoding("UTF-8"), "\x80")
t = "é".b.force_encoding("UTF-8")
p t.scrub("?")
try_scrub(t, "\x80")
u = ["c3a9"].pack("H*").force_encoding("UTF-8")
p u.scrub { "?" }
try_scrub(u, "\x80")
v = ["c3a9"].pack("H*").force_encoding("UTF-8")
v.replace("abc")
try_scrub(v, "\x80")
w = ["c3a9"].pack("H*").force_encoding("UTF-8")
w.clear
try_scrub(w, "\x80")

# A packed buffer has not been checked, even after a round trip to BINARY.
b = ["80"].pack("H*").force_encoding("UTF-8")
b.force_encoding("ASCII-8BIT")
try_scrub(b, "\x80")
try_scrub(b, "é")
try_scrub(b, "\xff".b)
try_scrub(b, "\x80")
packed = ["80"].pack("H*")
try_scrub(packed, "\x80")
p packed.valid_encoding?
try_scrub(packed, "\x80")
try_scrub("\x80".b, "\x80")
