s = +"a\nb\nc"
result = s.each_line do |line|
  s.clear
  p line, line.frozen?, line.encoding
end
p result.equal?(s), result

s = +"one,two,three"
s.each_line(",", chomp: true) do |line|
  s.replace("changed")
  p line
end
"a\0b\nc".b.each_line { |line| p line.bytes, line.encoding }
"\xff\n\xfe".each_line { |line| p line.bytes, line.valid_encoding? }
"a\r\nb\n".each_line(chomp: true) { |line| p line }
p "a\nb".each_line { |line| break line }
p "".each_line(nil) { |line| p line }
"a\n\nb".each_line("") { |line| p line }

sep = +"-"
"a-b-c".each_line(sep) { |line| p line; sep.replace("+") }
begin
  sep = +"-"
  "a-b-c".each_line(sep) { sep.clear }
rescue RuntimeError => e
  p e.message
end
