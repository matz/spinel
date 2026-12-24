class C
  def initialize; @k = +"a"; @h = {}; end
  def t
    @h[@k] = (@k = +"b"; 1)
    p @h
  end
end
C.new.t
