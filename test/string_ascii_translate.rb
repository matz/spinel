s = (+"aab\0").force_encoding("US-ASCII")
[s.tr("a", "x"), s.tr_s("a", "x"), s.tr("ab", ""), s.tr("a", "é"),
 s.tr("z", "é"), s.tr_s("z", "é"), s.tr("a", "é".b), s.tr("éa", "x")].each do |out|
  p [out.bytes, out.encoding.name]
end
p [s.bytes, s.encoding.name]

high = (+"éa").force_encoding("US-ASCII")
p high.tr("^a", "x").bytes
begin
  high.tr_s("a", "x")
rescue ArgumentError => error
  puts error.message
end
