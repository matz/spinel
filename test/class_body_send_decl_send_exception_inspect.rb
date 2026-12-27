# The send inspects an exception whose to_s runs the declaration
# (Exception#inspect calls to_s): Spinel keeps the rewrite.
class E < StandardError
  def initialize(k) = (@k = k; super("e"))
  def to_s
    @k.class_eval { attr_accessor :v }
    "e"
  end
end
class A
  @error = E.new(A)
end
def send(*a)
  @error.inspect
  nil
end
class A
  send(:attr_accessor, :v)
end
a = A.new
a.v = 5
p a.v
