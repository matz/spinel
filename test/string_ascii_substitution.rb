s = (+"abc").force_encoding("US-ASCII")
["x", "x".b, "é", "é".b, ""].each do |rep|
  [s.sub("b", rep), s.gsub("b", rep), s.sub(/b/, rep), s.gsub(/b/, rep), s.gsub(/z/, rep)].each do |out|
    p [out.bytes, out.encoding.name]
  end
end
