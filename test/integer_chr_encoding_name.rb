# Integer#chr given its encoding as a name in any case, or as a value
# known only at run time; US-ASCII holds 0..127 only.
p 256.chr('utf-8').bytes
p 0x3042.chr("Utf-8")
p 65.chr("us-ascii")
p 200.chr('binary').bytes
p 200.chr('ascii-8bit').encoding

['utf-8', 'UTF-8', 'Utf-8'].each do |enc|
  s = 7894.chr(enc)
  p [s, s.encoding]
end
[Encoding::UTF_8, Encoding::BINARY, "US-ASCII"].each do |enc|
  p 0x41.chr(enc).bytes
end

# BINARY asks for bytes: 0..127 is BINARY too, as "A".b is
p 65.chr("BINARY").encoding
p 65.chr(Encoding::BINARY).encoding
[Encoding::BINARY, "ascii-8bit"].each do |enc|
  p 0x41.chr(enc).encoding
end

[Encoding::US_ASCII, "US-ASCII"].each do |enc|
  begin
    0x80.chr(enc)
    puts "no error"
  rescue RangeError => e
    puts e.message
  end
end
["BINARY", Encoding::BINARY].each do |enc|
  begin
    0x100.chr(enc)
    puts "no error"
  rescue RangeError => e
    puts e.message
  end
end
begin
  0x110000.chr("UTF-8")
rescue RangeError => e
  puts e.message
end
encs = ["UTF-8", "no-such-encoding"]
encs.each do |enc|
  begin
    p 65.chr(enc)
  rescue ArgumentError => e
    puts e.message
  end
end
begin
  0x80.chr(Encoding::US_ASCII)
rescue RangeError => e
  puts e.message
end
begin
  0x100.chr(Encoding::BINARY)
rescue RangeError => e
  puts e.message
end
