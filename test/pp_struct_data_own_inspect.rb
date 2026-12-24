class Array; def inspect = "ARR"; end
S = Struct.new(:a) do
  def inspect = "S<#{a}>"
end
pp S.new(1)
pp [S.new(2)]
D = Data.define(:v) do
  def inspect = "D(#{v})"
end
pp D.new(1)
pp [D.new(2)]
