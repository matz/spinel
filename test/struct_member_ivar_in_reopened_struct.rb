S2 = Struct.new(:a)
class S2
  def h; @a = 4; [a, @a]; end
end
p S2.new(1).h
