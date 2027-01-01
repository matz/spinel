class A
  def initialize
    a, @h = 1, { k: :upcase, j: :size }
    p a
  end
  def go = @h.each { |k, v| p ["ab", "c"].map(&v) }
end
A.new.go

class B
  def initialize
    @h, (local, @ops) = { k: :downcase }, [:reverse, [:size, :upcase]]
    p ["ab", "c"].map(&local)
  end
  def go
    @h.each { |k, v| p ["AB", "C"].map(&v) }
    @ops.each { |op| p ["ab", "c"].map(&op) }
  end
end
B.new.go
