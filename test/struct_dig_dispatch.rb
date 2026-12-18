Entry = Data.define(:x)
Outer = Struct.new(:inner)
begin
  p Outer.new(Entry.new(x: 7)).dig(:inner, "x")
rescue TypeError => e
  p e.class
end
Row = Struct.new(:count) { def dig(k) = 99 }
p Outer.new(Row.new(17)).dig(:inner, "count")
