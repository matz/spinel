# The send compares an exception with another object, and Exception#==
# calls that object's exception, which runs the declaration: Spinel keeps
# the rewrite.
class Probe
  def initialize(k)
    @k = k
  end
  def exception(*)
    @k.class_eval { attr_accessor :v }
    StandardError.new("x")
  end
end
class A
  @error = StandardError.new("x")
  @probe = Probe.new(A)
end
def send(*a)
  @error == @probe
  nil
end
class A
  send(:attr_accessor, :v)
end
a = A.new
a.v = 5
p a.v
