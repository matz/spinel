# StringIO#set_encoding_by_bom finds the UTF-8, UTF-16LE/BE and UTF-32LE/BE
# byte order marks, skips the mark and answers the encoding, as CRuby's
# does (it knew UTF-8's alone). Spinel has no UTF-16/32 Strings, so under
# those marks the StringIO reads BINARY (a write raises NotImplementedError,
# where CRuby transcodes). A frozen StringIO raises FrozenError.
require "stringio"
["\xEF\xBB\xBFabc", "\xFF\xFE", "\xFF\xFEabc", "\xFF\xFE\x00", "\xFF\xFE\x00a", "\xFE\xFFab", "\xFF\xFE\x00\x00ab", "\x00\x00\xFE\xFFab", "abc", "", "\xFE"].each do |src|
  io = StringIO.new(src.b, "rb")
  e = io.set_encoding_by_bom
  p [e, io.external_encoding, io.pos, io.read.b]
end
io = StringIO.new(+"\xFF\xFEab".b)
io.set_encoding_by_bom
p io.read.b
io = StringIO.new
io.freeze
begin
  io.set_encoding_by_bom
rescue FrozenError => ex
  p ex.class
end
