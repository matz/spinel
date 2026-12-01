# A bare super in a Data's or keyword_init Struct's initialize(**kw) passes
# the keywords on, as CRuby's zsuper does.
P = Data.define(:x, :y) do
  def initialize(**kw)
    super
  end
end
p P.new(x: 1, y: 2)
p P.new(3, 4)
S = Struct.new(:a, :b, keyword_init: true) do
  def initialize(**kw)
    super
  end
end
p S.new(a: 1, b: 2)
Q = Data.define(:n) do
  def initialize(**kw)
    kw[:n] *= 10 if kw[:n]
    super
  end
end
p Q.new(n: 4)
