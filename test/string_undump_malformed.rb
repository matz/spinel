# String#undump decodes what String#dump makes and raises CRuby's
# RuntimeError for a malformed dump: a bad \x or \u escape, an unknown or
# malformed force_encoding suffix, a non-ASCII byte, a stray quote.
def t(s)
  r = s.undump
  p [r, r.encoding.to_s]
rescue RuntimeError => e
  puts "RuntimeError: #{e.message}"
end

t '"abc"'
t '"a\nb\t\e\"\\\#"'
t '"\s\0\q"'
t '"\x41\x7a"'
t '"\xe3\x81\x82"'
t "\"\\u3042\\u{41 42}\\u{1F600}\""
t '"\x"'
t '"\x3y"'
t "\"\\u\""
t "\"\\u{\""
t "\"\\u{3042\""
t "\"\\u12\""
t "\"\\u{110000}\""
t "\"\\ud800\""
t "\"\\u{1234567}\""
t "\"\\xE3\\u3042\""
t "\"\\u3042\\x41\""
t '"".force_encoding("BINARY"'
t '"".force_encoding("Unknown")'
t '"".force_encoding()'
t '"\xff".force_encoding("ASCII-8BIT")'
t '"a".force_encoding("UTF-8")'
t "\"\\u3042\".force_encoding(\"BINARY\")"
t "\"\u3042\""
t '" "" "'
t '"a'
t 'abc'
t '"a\\'
t '"a\"x"'
p "a\u3042\n\x01".dump.undump
