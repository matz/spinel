# Hash#store on a Hash read out of a mixed Array ignores a block given to it.
h = {}
x = [h, :emi][0]
x.store(:k, "a") { :ignored }
p h
pr = proc { :never }
p x.store(:j, 2, &pr)
nb = nil
p x.store(:m, 3, &nb)
p h
y = [{ 1 => 2 }, "s"][0]
p y.store(5, 6) { raise "no" }, y
s = [:sym, h][0]
p((s.store(1, 2) { } rescue $!.class))
class Box
  def store(k, v) = yield(k, v)
end
b = [Box.new, {}][0]
p b.store(1, 2) { |k, v| k + v }
c = [Box.new, {}][1]
p c.store(1, 2) { |k, v| k + v }, c
# ...and through public_send(*args, &block) beside a send whose &b is not
# shown to be a Proc
def fwd_st(obj, *args, &block) = obj.public_send(*args, &block)
def fwd_st_local(obj, b, *args) = obj.public_send(*args, &b)
g = {}
p fwd_st(g, :store, :a, 1), g
p fwd_st(Box.new, :store, 3, 4) { |k, v| k * v }
