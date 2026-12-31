[(+"aa\0\0bb").force_encoding("US-ASCII"), (+"ééaa").force_encoding("US-ASCII"), (+"\xFF\xFF").force_encoding("US-ASCII"), "ééaa".b, "ééaa"].each do |s|
  [s.squeeze, s.squeeze("a"), s.squeeze("^a")].each do |out|
    p [out.bytes, out.encoding.name]
  end
end

begin
  (+"éé").force_encoding("US-ASCII").squeeze("é")
rescue Encoding::CompatibilityError => error
  puts error.message
end

begin
  (+"aa").force_encoding("US-ASCII").squeeze((+"é").force_encoding("US-ASCII"))
rescue ArgumentError => error
  puts error.message
end
