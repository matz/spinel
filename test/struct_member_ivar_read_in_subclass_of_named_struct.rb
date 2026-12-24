S = Struct.new(:a, :b) do
  def f; @a = 5; [a, @a]; end
end
p S.new(1,2).f
class T < S; def g; @a; end; end
p T.new(1,2).g
