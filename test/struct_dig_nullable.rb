Row = Struct.new(:x)
Outer = Struct.new(:inner)
p Outer.new(Row.new(17)).dig(:inner, "x")
p Outer.new(nil).dig(:inner, "x")
