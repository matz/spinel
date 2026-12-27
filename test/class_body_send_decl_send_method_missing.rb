# A call in the send may reach a method_missing that runs the declaration:
# Spinel keeps the rewrite.
class Proxy < BasicObject
  def initialize(r)
    @r = r
  end
  def method_missing(n, *a)
    @r.class_eval { attr_accessor :v }
    ""
  end
end
class A
  @proxy = Proxy.new(A)
end
def send(*a)
  @proxy.to_s
  nil
end
class A
  send(:attr_accessor, :v)
end
a = A.new
a.v = 5
p a.v
