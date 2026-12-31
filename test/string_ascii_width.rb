s = +"é\0x"
["US-ASCII", "UTF-8", "ASCII-8BIT", "US-ASCII"].each do |name|
  s.force_encoding(name)
  p [s.length, s.size, s.bytesize, s.valid_encoding?, s.ascii_only?]
  p [s[1].bytes, s[-3, 2].bytes, s.index("x"), s.rindex("x"), s.index("x", 2)]
  begin
    p s.ord
  rescue ArgumentError => error
    puts error.message
  end
end
