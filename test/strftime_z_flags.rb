# %z under the `-` `_` `0` flags, a width, and one to three colons: `-`
# writes a UTC time's offset as -0000, `_` drops the hour's leading zero and
# pads with spaces before the sign, a width counts the whole field, and the
# last of `0` `_` `-` picks the padding. Colons are taken only right before z.
ts = [Time.utc(2000, 1, 1), Time.new(2000, 1, 1, 0, 0, 0, "+09:00"),
      Time.new(2000, 1, 1, 0, 0, 0, "-03:30"), Time.new(2000, 1, 1, 0, 0, 0, "+05:45"),
      Time.new(2000, 1, 1, 0, 0, 0, "-00:30"), Time.new(2000, 1, 1, 0, 0, 0, "+00:00"),
      Time.new(2000, 1, 1, 0, 0, 0, "-11:00"), Time.new(2000, 1, 1, 0, 0, 0, 3723)]
["%-z", "%_z", "%0z", "%^z", "%-7z", "%_7z", "%-_z", "%_-z", "%0_z", "%_0z", "%-0z",
 "%-:z", "%_:z", "%-::z", "%_::z", "%-:::z", "%_:::z", "%-_10z",
 "%:7z", "%::::z", "%:d", "%10-z", "%:"].each do |f|
  puts "#{f} " + ts.map { |t| t.strftime(f).inspect }.join(" ")
end
