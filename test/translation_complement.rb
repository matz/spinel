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
