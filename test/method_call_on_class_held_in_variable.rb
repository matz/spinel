class A
  def self.select(*a) = [:A, a]
  def self.pick(x) = [:A, x]
end
class B < A
  def self.pick(x) = [:B, x]
end
class O
  def pick(x) = [:O, x]
  private def hidden(x) = [:hidden, x]
end
def call_select(r, *a) = r.method(:select).call(*a)
p call_select(A, 3)
p call_select(B, 4, 5)
def call_pick(r, x) = r.method(:pick).call(x)
p call_pick(A, 1)
p call_pick(B, 2)
p call_pick(O.new, 3)
def call_hidden(r) = r.method(:hidden).call(9)
p call_hidden(O.new)
begin
  call_pick(Object.new, 4)
rescue NameError => e
  p e.class
  p e.message
end
