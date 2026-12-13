# A to_str key of a Data keyword splat, with nothing else in the program calling to_str
P = Data.define(:x, :y)
class K; def to_str = "x"; end
p P.new(**{K.new => 1, y: 2})
