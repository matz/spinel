# Parentheses in a statement's place around a call that answers no value
# (a reinitialize through send), under a condition.
class PsiErr < RuntimeError
  def initialize(c)
    super("f#{c}")
  end
end
e = PsiErr.new(4)
(e.send(:initialize, 5) if ARGV.size < 100)
puts e.message
(ARGV.size < 100 ? e.send(:initialize, 6) : nil)
puts e.message

class PsiA
  def initialize(c) = (@c = c)
  def c = @c
end
class PsiB < PsiA; end
b = PsiB.new(4)
(ARGV.size < 100 ? b.send(:initialize, 5) : nil)
p b.c
(b.send(:initialize, 7); p b.c)
x = 0
(x += 1; x += 2)
p x
