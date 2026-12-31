s = (+"abc").force_encoding("US-ASCII")
[s.gsub(/b/, {"b" => "x"}), s.gsub(/b/, {"b" => "x".b}),
 s.gsub(/b/, {"x" => "y"}), s.gsub(/z/, {"z" => "é"}),
 s.gsub(/[ab]/, {"a" => "é", "b" => "x"}),
 s.gsub(/[ab]/, {"a" => "x", "b" => "é".b})].each do |out|
  p [out.bytes, out.encoding.name]
end
