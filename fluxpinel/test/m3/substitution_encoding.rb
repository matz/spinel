s = (+"abc").force_encoding("US-ASCII")
[s.gsub(/b/, {"b" => "x"}), s.gsub(/a/) { "y".b }, s.sub(/b/) { "é" },
 s.gsub(/b/) { "é".b }, s.gsub(/z/) { "é" }].each do |out|
  p [out.bytes, out.encoding.name]
end
s.gsub!(/b/) { "z" }
p [s.bytes, s.encoding.name]
