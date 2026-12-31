s = (+"ab\0ca").force_encoding("US-ASCII")
[s.delete("a"), s.delete("a-z", "^c"), s.delete("^z"), s.delete("é")].each do |out|
  p [out.bytes, out.encoding.name]
end

high = (+"é").force_encoding("US-ASCII")
["a", "é", "é".b, high].each do |set|
  begin
    p high.count(set)
  rescue ArgumentError, Encoding::CompatibilityError => error
    puts error.message
  end
  begin
    p high.delete(set).bytes
  rescue ArgumentError, Encoding::CompatibilityError => error
    puts error.message
  end
end

["é", "é".b, s].each do |text|
  begin
    p text.count(high)
  rescue ArgumentError, Encoding::CompatibilityError => error
    puts error.message
  end
end
