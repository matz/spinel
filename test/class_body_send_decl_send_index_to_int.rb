# A send that indexes its rest array with an object runs that object's
# to_int, which may run the declaration: Spinel keeps the rewrite.
class Idx
  def initialize(r)
    @r = r
  end
  def to_int
    @r.class_eval { attr_accessor :v }
    0
  end
end
class A
  @i = Idx.new(A)
end
def send(*a)
  a[@i]
  nil
end
class A
  send(:attr_accessor, :v)
end
a = A.new
a.v = 5
p a.v
