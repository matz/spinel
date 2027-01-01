require_relative "rangeget"
[1..3, 1...30, "a".."c", (1..), (..2.5), (1...2.5), Range.new(nil, nil, true)].each do |r|
  p RangeGet.fields(r)
end
[-3, -2, -1, -4, 3].each do |index|
  p RangeGet.field(1...30, index)
rescue IndexError => e
  p e.message
end
