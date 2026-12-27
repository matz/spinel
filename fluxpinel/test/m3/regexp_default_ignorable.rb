# \p{Default_Ignorable_Code_Point}, which addressable reads for a hostname
r = /\p{Default_Ignorable_Code_Point}/
p (0..0x10ffff).step(3).count { |c| !(0xd800..0xdfff).cover?(c) && [c].pack("U").match?(r) }
[0xad, 0x34f, 0x200b, 0x200c, 0x2060, 0xfe0f, 0xfeff, 0xe0001, 0x20, 0x41, 0x7f, 0x2010, 0xfff9].each do |c|
  s = [c].pack("U")
  p [c.to_s(16), s.match?(r), s.match?(/\p{DI}/), s.match?(/\P{default ignorable code point}/), s.match?(/[^\p{^DI}]/)]
end
shown = /[\p{Cc}\p{Cf}[\p{Default_Ignorable_Code_Point}&&\P{Cf}]]/
p "a\u200bb\u034fc\n".scan(shown).map(&:ord)
