class Integer
  def other_succ = 1
  private :other_succ
  alias succ other_succ unless ARGV.empty?
end
n = ARGV.empty? ? nil : 1
p n.respond_to?(:succ)
p 1.respond_to?(:succ)

class Float
  def other_ceil = 1
  private :other_ceil
  alias ceil other_ceil unless ARGV.empty?
end
f = ARGV.empty? ? nil : 1.5
p f.respond_to?(:ceil)
