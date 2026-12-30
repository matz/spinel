require_relative "inum"
def read_number
  yield
rescue ArgumentError => e
  [e.class, e.message]
end
["12", "-12", "0x1f", "0b11", "017", "1_000", " 5", "z", "", "12x", "9" * 30, "+3", "0o7", "0d12", " +0Xff"].each do |s|
  [10, 16, 2, 8, 0, 36, -10, -16, -1].each do |base|
    [false, true].each do |strict|
      p [s, base, strict, read_number { Inum.parse(s, base, strict) }, read_number { Inum.parse_cstr(s, base, strict) }]
    end
  end
  p read_number { Inum.legacy(s, 0) }, read_number { Inum.legacy(s, 10) }
end
p read_number { Inum.parse("1\0b", 10, true) }, Inum.parse("1\0b", 10, false)
p read_number { Inum.parse("1", 37, false) }, read_number { Inum.parse("1", 1, true) }
