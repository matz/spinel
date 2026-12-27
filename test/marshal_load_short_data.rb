# a key that is no Symbol, and a count cut short
def t(s)
  p Marshal.load(s.b)
rescue => e
  p [e.class, e.message]
end
t "\x04\bo:\vObject\x06Ii\x06\x00T"
t "\x04\bI/\x06a\x00\x06Ii\x06\x00T"
t "\x04\bI/\x06a\x00\x01"
t "\x04\bI/\x06a\x00"
t "\x04\bI/\x06a\x00\x06:\x06ET"
t "\x04\bi\x01"
t "\x04\bi\x02\x01"
t "\x04\b["
t "\x04\bi"
t "\x04\b\""
t "\x04\bI\"\x06a\x06:\x06ET"
p Marshal.load(Marshal.dump([1, 300, -300, 70000, -70000, "é", :é, { a: 1.5 }]))
# a link to a symbol the record does not hold
["\x04\bo:\vObject\x06;\x06T", "\x04\b;\x06", "\x04\b[\x07:\x06a;\x06", "\x04\bo;\x06\x00", "\x04\bI/\x06a\x00\x06;\x07F", "\x04\b;\xFA"].each do |s|
  p Marshal.load(s.b)
rescue ArgumentError => e
  puts e.message
end
p Marshal.load("\x04\b[\b:\x06a;\x00;\x00".b)
