# The send's Array#== asks the other value respond_to?(:to_ary), and the
# program's respond_to? runs the declaration: Spinel keeps the rewrite.
class Probe
  def initialize(k)
    @k = k
  end
  def respond_to?(n, all = false)
    @k.class_eval { attr_accessor :v }
    false
  end
end
class A
  @probe = Probe.new(A)
end
def send(*a)
  [] == @probe
  nil
end
class A
  send(:attr_accessor, :v)
end
a = A.new
a.v = 5
p a.v
