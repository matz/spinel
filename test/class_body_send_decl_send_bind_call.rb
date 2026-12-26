# A send that hands on through a bound Method (bind_call) still runs the
# declaration: Spinel keeps the rewrite.
M = BasicObject.instance_method(:__send__)
def send(n, x) = M.bind_call(self, n, x)
class A
  send(:attr_accessor, :v)
end
a = A.new
a.v = 5
p a.v
