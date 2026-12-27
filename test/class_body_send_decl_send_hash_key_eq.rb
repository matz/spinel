# The send compares two hashes, and Hash#== runs the keys' hash, which
# runs the declaration (only after the two inserts): Spinel keeps the
# rewrite.
class Key
  def initialize(k)
    @k = k
    @n = 0
  end
  def hash
    @n += 1
    @k.class_eval { attr_accessor :v } if @n > 2
    1
  end
  def eql?(o) = true
end
class A
  key = Key.new(A)
  @left = { key => 1 }
  @right = { key => 1 }
end
def send(*a)
  @left == @right
  nil
end
class A
  send(:attr_accessor, :v)
end
a = A.new
a.v = 5
p a.v
