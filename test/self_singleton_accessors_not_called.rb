# right before: the statement does not run, or the accessor is not called on the object
class A < Array
  def on
    class << self; attr_accessor :first; end
    self
  end
  alias old_size size
end
a = A.new([1, 2]).on
q = [[4, 5], a]
p q[0].first, q[1].last, a.length, a, a == [1, 2], a.instance_variables, a.old_size
b = A.new([8])
p b.first, b.first(1), b.respond_to?(:first), b.method(:first).call
class N < StandardError
  def x = 1
  alias y x
  def on
    class << self; attr_reader :x; end
    self
  end
end
n = N.new("m").on
p n.y, n.message, n.instance_variables, N.instance_methods(false).sort
p A.instance_methods(false).sort
