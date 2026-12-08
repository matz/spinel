# String#codepoints and #each_codepoint raise ArgumentError for a UTF-8
# String whose bytes are not valid UTF-8; a BINARY String's codepoints are
# its bytes.
def t
  r = yield
  p r
rescue ArgumentError => e
  puts "ArgumentError: #{e.message}"
end

s = "\xDF".dup.force_encoding(Encoding::UTF_8)
p s.valid_encoding?
t { s.codepoints }
t { s.each_codepoint.to_a }
t { s.send(:codepoints) }
t { ("ab" + s + "c").codepoints }
t { "héllo".codepoints }
t { s.b.codepoints }
t { "\xE3\x81".dup.force_encoding("UTF-8").codepoints }
e = s.each_codepoint
p e.class
t { e.to_a }
t { e.next }
p e.size
p "héllo".each_codepoint.size
p ("a" + s).each_codepoint.size
