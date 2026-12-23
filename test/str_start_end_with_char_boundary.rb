# start_with? and end_with? match whole characters: "\xC3\xA9" (é) neither
# starts with its lead byte nor ends with its continuation byte, as CRuby
# checks the split falls on a character boundary. The byte comparison here
# answered true, for a String, a Symbol and a boxed value alike, and
# delete_prefix and delete_suffix cut the partial character away. A BINARY
# string is bytes, so every split is a boundary there.
s = "\xC3\xA9"
p [s.start_with?("\xC3"), s.end_with?("\xA9"), s.start_with?("é"), s.end_with?("é"), s.start_with?(""), s.end_with?("")]
p [s.delete_prefix("\xC3"), s.delete_suffix("\xA9"), s.delete_prefix("é"), s.delete_suffix("é")]
t = "あい"
p [t.start_with?("\xE3"), t.start_with?("\xE3\x81"), t.start_with?("あ"), t.start_with?("x", "\xE3"), t.start_with?("x", "あ"), t.end_with?("\x84"), t.end_with?("い"), t.end_with?("あい")]
p [t.delete_prefix("\xE3\x81"), t.delete_suffix("\x84"), t.delete_prefix("あ"), t.delete_suffix("い")]
y = s.to_sym
p [y.start_with?("\xC3"), y.end_with?("\xA9"), y.start_with?("é"), y.end_with?("é")]
z = :"あい"
p [z.start_with?("\xE3"), z.end_with?("\x84"), z.start_with?("あ"), z.end_with?("い"), z.start_with?("x", "あ")]
poly = [y, 1].first
p [poly.start_with?("\xC3"), poly.end_with?("\xA9"), poly.start_with?("é")]
ps = [s, 1].first
p [ps.start_with?("\xC3"), ps.end_with?("\xA9"), ps.start_with?("é"), ps.delete_prefix("\xC3"), ps.delete_suffix("é")]
b = "\xC3\xA9".b
p [b.start_with?("\xC3".b), b.end_with?("\xA9".b), b.delete_prefix("\xC3".b).bytes, b.delete_suffix("\xA9".b).bytes]
p ["abc".start_with?("ab"), "abc".end_with?("bc"), "abc".start_with?("abcd"), "abc".delete_prefix("ab"), "abc".delete_suffix("bc")]
