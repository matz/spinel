S = Struct.new(:a, :b)
class T < S
  def sub; @a = :sub; [a, @a]; end
end
t = T.new(8, 9)
p t.sub, t.to_a
