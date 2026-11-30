# Struct#to_h and Data#to_h with a block whose value is no [k, v] literal:
# the pair it answers, taken apart at run time, any kind of key.
Point = Struct.new(:x, :y)
pt = Point.new(1, 2)
p pt.to_h { |k, v| v > 1 ? [k, v] : [k, 0] }
D = Data.define(:a, :b)
d = D.new(a: 1, b: 2)
p d.to_h { |k, v| pair = [k.to_s, v * 10]; pair }
begin
  pt.to_h { |k, v| 5 }
rescue TypeError => e
  p e.message
end
