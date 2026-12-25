class C
  def two(a, b) = a + b
  def opt(a, b = 1) = a + b
end
c = C.new
ms = [c.method(:two), c.method(:opt)]
ms.each { |m| p [m.arity, m.to_proc.arity] }
