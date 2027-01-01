require_relative "strdbl"

["1.5", " 2.5", "1e3", "1_0.5", "-0.0", ".5", "0x1p3", "1e400"].each do |s|
  [true, false].each { |strict| p [DoubleReader.string(s, strict), DoubleReader.cstr(s, strict)] }
end
["x", "", "1.5x", "1e", "5."].each do |s|
  p [DoubleReader.string(s, false), DoubleReader.cstr(s, false)]
end
p DoubleReader.string("12\0.3", false)
# (past the 511 bytes the helper first copies)
["0" * 510 + "1", "0" * 511 + "1", "0" * 2000 + "2.5"].each do |s|
  p [DoubleReader.string(s, false), DoubleReader.cstr(s, false)]
end
