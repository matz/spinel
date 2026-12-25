class NilClass
  def -(o) = :nilminus
end
class K
  def initialize(f); @a = f ? [1, 2] : nil; end
  def go = @a - [1]
end
p K.new(false).go
