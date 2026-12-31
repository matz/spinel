# unpack's U reads UTF-8 by the rules of the old, longer form: 5 and 6 bytes are taken, a character longer than its
# codepoint needs is refused, and one cut off by the end of the String says how many bytes are missing.
def try(what)
  p yield
rescue ArgumentError => e
  puts "#{what}: #{e.message}"
end

["\xE3", "\xE3\x81", "\xC3", "\xF0\x9F", "a\xF0\x9F\x98", "\xF8\x88\x80", "\xFC\x80", "\xE3a", "\xE3\x81a", "\xF0\x9Fab",
 "\xFF", "\xFE", "\x80", "ab\x80", "\xC0\x80", "\xC1\xBF", "\xE0\x80\x80", "\xE0\x9F\xBF", "\xE0\xA0\x80", "\xF0\x80\x80\x80",
 "\xF0\x8F\xBF\xBF", "\xF0\x90\x80\x80", "\xF4\x90\x80\x80", "\xF7\xBF\xBF\xBF", "\xF8\x80\x80\x80\x80", "\xF8\x88\x80\x80\x80",
 "\xFC\x80\x80\x80\x80\x80", "\xFC\x84\x80\x80\x80\x80", "\xFD\xBF\xBF\xBF\xBF\xBF", "\xED\xA0\x80", "\xED\xA0\x80z", "z\xE0\xA0\x80\xF8\x88\x80\x80\x80z"].each do |s|
  name = s.b.inspect
  try("#{name} U*") { s.unpack("U*") }
  try("#{name} U") { s.unpack("U") }
  try("#{name} U1") { s.unpack1("U") }
  try("#{name} CU*") { s.unpack("CU*") }
end

try("offset") { "ab\xE3\x81".unpack("U*", offset: 2) }
try("offset 1") { "ab\xE3\x81".unpack1("@2U") }
try("two") { "é\xC0\xAF".unpack("U2") }
long = "aéあ😀" * 300
p long.unpack("U*").sum, long.unpack("U*").size, long.unpack("U*").pack("U*") == long
try("long") { (long + "\xE3").unpack("U*") }
ints = "é\u{10FFFF}あ".unpack("U*")
ints.each { |i| puts i + 1 }
