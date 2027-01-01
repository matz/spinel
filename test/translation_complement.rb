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
