s = (+"abc").force_encoding("US-ASCII")
[s.gsub(/b/) { "x" }, s.gsub(/b/) { "x".b }, s.gsub(/b/) { "é" },
 s.gsub(/b/) { "é".b }, s.gsub(/z/) { "é" }, s.gsub(/./) { "" }].each do |out|
  p [out.bytes, out.encoding.name]
end
p s.gsub(/b/) { $& }.encoding.name
p s.gsub(/b/).each { "x" }.encoding.name
