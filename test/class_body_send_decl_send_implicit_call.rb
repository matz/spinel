# A send that hands on through a call Ruby makes without a written call (=== for a
# when) still runs the declaration: Spinel keeps the rewrite.
F = ->(r) { r.__send__(:attr_accessor, :v); false }
def send(n, x)
  case self
  when F then 1
  end
  nil
end
class A
  send(:attr_accessor, :v)
end
a = A.new
a.v = 5
p a.v
