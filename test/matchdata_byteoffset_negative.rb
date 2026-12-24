m = /(a)(b)?(c)/.match("ac")
begin
  p m.byteoffset(-1)
rescue IndexError => e
  puts "IndexError"
end
