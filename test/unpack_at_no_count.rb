# unpack's @ with no count goes to the start, and @* moves by what remains past the position
s = "\x01\x02\x03\x04"
p s.unpack("C2@C"), s.unpack("C@2C@C"), s.unpack("C2@0C"), s.unpack("C2@3C")
p s.unpack("C2@*C"), s.unpack("C@*C"), s.unpack("@*C"), s.unpack("@4C"), s.unpack1("@C")
p s.unpack("C@C", offset: 1), s.unpack("C@1C", offset: 1)
begin
  s.unpack("@5C")
rescue ArgumentError => e
  puts e.message
end
