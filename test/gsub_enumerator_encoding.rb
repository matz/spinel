# A walk can finish without appending any bytes to the output buffer.
["".b, "", (+"").force_encoding("US-ASCII")].each do |s|
  p s.gsub(/x/).with_index { "a" }.encoding.name
  p s.gsub("x").each { "a" }.encoding.name
end
p "x".b.gsub(/x/).with_index { "" }.encoding.name
p "x".b.gsub(/x/).with_index { "é" }.encoding.name
p "x\xff".b.gsub(/x/).with_index { "a" }.bytes
