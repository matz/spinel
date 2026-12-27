# unpack("u") reads malformed text as CRuby's reader does: a line starts
# with a length byte in "!".."`", a byte outside " ".."`" inside a line is
# a zero that is not taken, one byte after a line is a checksum, and the
# lengths are cut at 3/4 of the input.
["", "\x01", "\x01\x02\x03", "\xff" * 9, "abc def", "M", "%a", "#86)C\n#86)C",
 "!8\x00X", "!8", "!8XYZ", "\"8", "M86)C", "!8\x00", "!8\x00XYZW", "#86)C\r\n#86)C",
 "#86)CZ#86)C", ["hello world, " * 5].pack("u")].each do |s|
  p [s, s.b.unpack("u"), s.b.unpack1("u")]
end
