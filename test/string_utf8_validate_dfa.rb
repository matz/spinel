# valid_encoding? and length over the shapes the UTF-8 check tells apart:
# ASCII runs around multibyte characters, each restricted second byte, a
# character cut at the end, and malformed bytes counted one each
samples = [
  "", "a", "abcdefgh" * 5, "日本語", "x" * 37 + "語" + "y" * 41,
  "é" * 70, "😀" * 20 + "z", "Русский " * 9,
  "\xE0\xA0\x80", "\xE0\x80\x80", "\xED\x9F\xBF", "\xED\xA0\x80",
  "\xF0\x90\x80\x80", "\xF0\x8F\xBF\xBF", "\xF4\x8F\xBF\xBF", "\xF4\x90\x80\x80",
  "\xC2\x80", "\xC1\xBF", "\xF5\x80\x80\x80", "\x80", "abc\xE3\x81", "abc\xE3\x81\x82",
  "a" * 16 + "\xFF" + "b" * 16, "日本" * 40 + "\xE3", "\xE3\x81\x82" * 30 + "\x80\x80",
]
samples.each do |s|
  t = s.dup.force_encoding("UTF-8")
  puts "#{t.bytesize} #{t.valid_encoding?} #{t.length}"
end
