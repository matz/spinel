# A Symbol ivar initialize writes on one path alone is nil after the other,
# read through a method, a reader and on an allocated object.
class SymBox
  def initialize(flag)
    @s = :a if flag
    @t = :b
  end
  attr_reader :s
  def reads = [@s, @t]
end
b = SymBox.new(ARGV.size > 5)
p b.reads, b.s, b.s.nil?
c = SymBox.allocate
p c.reads
