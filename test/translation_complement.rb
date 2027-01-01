# A complemented byte table and a complemented wide set take different paths.
p "abc".tr("^a", "é").bytes
p "x".tr("^é", "éê").bytes
p "x".tr("^a", "🙂").bytes
p "x".tr("^Ā", "🙂").bytes
p "é".tr("^a", "🙂").bytes
p "x🙂🙂y".tr_s("^a", "é")
p "x🙂🙂y".tr_s("^Ā", "é")
p "x🙂🙂y".tr_s("^a", "")
p "x🙂🙂y".tr("^a", "_")
p "x".tr_s("^é", "é").bytes
s = +"🙂"
p s.tr_s!("^a", "x"), s

s = "b".tr("^a", "é")
p s.bytes, s.valid_encoding?, s.ascii_only?
t = +"abc"
t.tr!("^a", "é")
p t.bytes, t.valid_encoding?, t.ascii_only?

# The preserved coderange affects later byte translations and binary copies.
p s.tr("é", "A").bytes, s.tr("è", "A").bytes
b = s.b
p s == b, b.eql?(s), s <=> b, s.hash == b.hash
p({s => 1}[b], {b => 2}[s], {s => 3}["\xe9".b])
p "é" == "é".b, {"é" => 4}["é".b]
pair = "x".tr("^a", "Ã") + "x".tr("^a", "©")
p pair.tr("^a", "é").bytes, pair.tr_s("é", "A").bytes
begin
  p s.tr_s("é", "A").bytes
rescue ArgumentError => e
  p e.message
end
p pair.tr_s("^é", "A").ascii_only?, pair.tr("Ā", "é").ascii_only?

# A second complemented tr checks the input byte for the resulting coderange.
again = s.tr("^a", "A")
p again.bytes, again.length, again.ascii_only?, again.valid_encoding?
p again.b.ascii_only?, again == again.b, again.hash == again.b.hash
p again.dup.ascii_only?, {again => 1}[again.dup]
p again.tr("^a", "é").bytes
again.setbyte(0, 66)
p again.ascii_only?
mut = s.dup
mut.tr!("^a", "é")
p mut.ascii_only?, mut.valid_encoding?
mut.replace("a")
p mut.ascii_only?

# Character sets are decoded as UTF-8 even when their coderange is seven-bit.
p "x".tr("x", pair).bytes, "x".tr("^a", pair).bytes, "é".tr(pair, "y")
p "".tr(s, s)
begin
  p "x".tr("x", s).bytes
rescue ArgumentError => e
  p e.message
end
begin
  p "é".tr(s, "y")
rescue ArgumentError => e
  p e.message
end
p pair.chars.map(&:bytes), pair.count("é"), pair.delete("é"), (pair + pair).squeeze("é")
p s.count("a"), (s + s).squeeze("^a").bytes
begin
  p s.count("^a")
rescue ArgumentError => e
  p e.message
end
begin
  p s.delete("é").bytes
rescue ArgumentError => e
  p e.message
end
begin
  p s.squeeze("é").bytes
rescue ArgumentError => e
  p e.message
end

# The source set chooses the input decoder, the replacement can change the output encoding.
p s.tr_s("\xff".b, "A").bytes, s.tr("\xff".b, "").bytes
begin
  p s.tr_s("^a", "\xff".b).bytes
rescue ArgumentError => e
  p e.message
end
p pair.tr_s("a", "\xff".b).bytes
p "x".b.tr("^a", "é").bytes, "x".b.tr("^a", "é").encoding

# sub uses the subject slice. gsub looks up the bytes of each match.
h = {pair => "A", "é" => "C"}
p pair.sub(/é/, h), pair.gsub(/é/, h), pair.sub("é", h), pair.gsub(pair, h)
wide = "x".tr("^a", "ð") + "x".tr("^a", "\u009f") + "x".tr("^a", "\u0099") + "x".tr("^a", "\u0082")
begin
  p wide.tr_s("^a", "\xff".b).bytes
rescue RangeError => e
  p e.message
end

# A match retains its subject. Copying it into a String keeps the coderange.
/(A)/ =~ "b".tr("^a", "é").tr("^a", "A")
subject = $~.string
p subject.bytes, subject.ascii_only?, $~.string.ascii_only?

# Well-formed UTF-8 bytes can still be invalid in the set's declared encoding.
bad = "é".dup.force_encoding("US-ASCII")
begin
  p "x".tr("x", bad).bytes
rescue ArgumentError => e
  p e.message
end
begin
  p "x".tr_s(bad, "a").bytes
rescue ArgumentError => e
  p e.message
end
begin
  p "x".tr_s("x", bad).bytes
rescue ArgumentError => e
  p e.message
end
begin
  p "x".tr("é", bad)
rescue Encoding::CompatibilityError => e
  p e.message
end
# An empty source reads no replacement character. tr_s can still change encoding.
p "x".tr("", bad).encoding, "x".b.tr_s("", bad).encoding
z = +"\0"
p z.tr_s!("", bad), z.encoding

# A miss preserves the coderange, even when the bytes alone suggest ASCII.
v = "b".tr("^a", "é").tr("^a", "A")
p v.tr_s("x", "z").ascii_only?, v.b.tr("x", "z").ascii_only?, v.b.tr_s("x", "z").ascii_only?
p v.tr_s("A", "z").ascii_only?, "é".b.tr("^A", "z").ascii_only?, "x".b.tr("^A", "\xff".b).ascii_only?
/A/ =~ v.b
p $~.string.ascii_only?
v.setbyte(0, 255)
p v.valid_encoding?

# Changing the destination encoding must preserve the source coderange.
text = "b".tr("^a", "é").tr("^a", "A")
binary = text.b
dst = +"x"
dst.replace(binary)
p binary.ascii_only?, dst.ascii_only?, dst.encoding
dst.replace(dst)
p dst.ascii_only?
dst.replace(text)
p dst.ascii_only?, dst.encoding
dst.replace("x")
p dst.ascii_only?

# Keys in the same probe chain must retain their encoded hashes.
s = "b".tr("^a", "\u00e9").freeze
t = [233].pack("C").force_encoding("UTF-8").freeze
h = {}
["M", "*", '"'].each { |k| h[k] = 1 }
h[t] = 88
p h[s]

# A binary pattern does not change the encoding of the matched text.
pair = "x".tr("^a", "\u00c3") + "x".tr("^a", "\u00a9")
lookup = {"é" => "text", "é".b => "binary"}
p "é".sub(pair.b, lookup), "é".gsub(pair.b, lookup)
bad = "é".dup.force_encoding("US-ASCII")
begin
  p "x".squeeze(bad)
rescue ArgumentError => e
  p e.message
end

# A literal pattern can have a different coderange from its matched bytes.
pattern = "b".tr("^a", "é").tr("^a", "A")
choices = {pattern => "flagged", "A" => "plain"}
p "A".sub(pattern, choices), "A".gsub(pattern, choices)
p pattern.sub(pattern, choices), pattern.gsub(pattern, choices)

# A set marked seven-bit is decoded in the receiver's encoding.
set = "b".tr("^a", "é")
["UTF-8", "US-ASCII"].each do |encoding|
  begin
    p "x".dup.force_encoding(encoding).squeeze(set)
  rescue ArgumentError => e
    p e.message
  end
end

ascii = "x".dup.force_encoding("US-ASCII")
begin
  p ascii.count(pair)
rescue ArgumentError => e
  p e.message
end
begin
  p "x".delete(set.b)
rescue ArgumentError => e
  p e.message
end

# An ASCII append preserves a known non-ASCII coderange even across growth.
a = "b".tr("^a", "é").tr("^a", "A")
a << "x"
p a.bytes, a.ascii_only?
a << ("z" * 90)
p a.ascii_only?
a.setbyte(0, 66)
p a.ascii_only?

# Switching from binary to UTF-8 clears a non-ASCII result's coderange.
b = "b".tr("^a", "é").b
r = b.tr("^a", "Ā")
p r.bytes, r.ascii_only?, r.encoding
r = b.tr("^a", "é")
p r.ascii_only?, r.valid_encoding?

# Unmatched binary bytes are characters to re-encode in the new encoding.
r = b.tr("a", "é")
p r.bytes, r.ascii_only?, r.encoding
r = b.tr_s("a", "é")
p r.bytes, r.ascii_only?, r.encoding
begin
  p b.tr("é", "é").bytes
rescue ArgumentError => e
  p e.message
end

# concat gathers its operands before appending them to the receiver.
a = "b".tr("^a", "é").tr("^a", "A")
a.concat("x", "y")
p a.bytes, a.ascii_only?
a.concat("z" * 90)
p a.ascii_only?
b = "b".tr("^a", "é").b
p b.tr!("a", "é").bytes, b.encoding

# A match and its captures are slices of the subject, including backreferences.
s = "b".tr("^a", "é")
m = s.match(/(.)/)
p m[0].bytes, m[0].ascii_only?, m[0].valid_encoding?
p m[1].ascii_only?, m.captures[0].ascii_only?, $1.ascii_only?, $&.ascii_only?
p s.scan(/./)[0].ascii_only?, s.scan(/(.)/)[0][0].ascii_only?
m = "bab".tr("^a", "é").match(/a/)
p m.pre_match.ascii_only?, m.post_match.ascii_only?
m = "A".match(/(x)?A/)
p m[1], m.captures[0]

# A valid non-ASCII coderange can come from either operand, even for ASCII bytes.
v = s.tr("^a", "A")
a = v.dup
a << v.dup
p a.bytes, a.ascii_only?
a = v.dup
a.concat(v.dup, "x")
p a.ascii_only?
a = +"x"
a << v
p a.ascii_only?, (v + v).ascii_only?, ("x" + v).ascii_only?
a = v.dup
a << "\xff".dup.force_encoding("UTF-8")
p a.valid_encoding?
a = +"é"
a << s
p a.ascii_only?, a.valid_encoding?
p ("é" + s).valid_encoding?

# A copy made after retagging still has to check the joined bytes.
raw = "é".b.dup.force_encoding("UTF-8")
copy = raw.dup
copy << s
p copy.valid_encoding?

# A long ASCII literal preserves a translated seven-bit coderange.
s = "b".tr("^a", "é")
r = s + "0123456789012345678901234567890123456789012345678901234567890123"
p r.bytesize, r.ascii_only?, r.valid_encoding?
r = s + "01234567890123456789012345678901234567890123456789012345678901234"
p r.bytesize, r.ascii_only?, r.valid_encoding?
r = s + "0123456789012345678901234567890123456789012345678901234567890123é"
p r.bytesize, r.ascii_only?, r.valid_encoding?

# The prefix of concat includes every operand already accepted.
a = +"é"
a.concat("é", s)
p a.bytes, a.ascii_only?, a.valid_encoding?
b = +"é"
b.concat("\xff".dup.force_encoding("UTF-8"), s)
p b.valid_encoding?

# An empty source checks encoding compatibility but reads no replacement.
bad = "\xe9".dup.force_encoding("UTF-8")
r = "x".b.tr("", bad)
p r.bytes, r.encoding
r = "x".b.tr_s("", bad)
p r.bytes, r.encoding
r = "b".tr("^a", "é").b.tr_s("", bad)
p r.bytes, r.encoding
a = +"x".b
p a.tr!("", bad), a.encoding
p a.tr_s!("", bad), a.encoding
begin
  p "x".b.tr("x", bad)
rescue ArgumentError => e
  p e.message
end
begin
  p "\xff".b.tr("", bad)
rescue Encoding::CompatibilityError => e
  p e.message
end
