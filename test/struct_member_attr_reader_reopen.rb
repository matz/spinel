S = Struct.new(:a, :b)
s = S.new(1, 2)
class S; attr_reader :a; end
p s.a
