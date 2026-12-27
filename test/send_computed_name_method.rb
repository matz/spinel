# A send whose name the run gives may be Object's `method`: the Method it
# answers is called, with arguments of another type than the send's own.
class Resp
  def append(x) = "a#{x}"
  def pair(a, b = 2) = [a, b]
  def go(m, *a) = send(m, *a)
  def pub(m, *a) = public_send(m, *a)
  private def hid = "hidden"
end
class SubResp < Resp
  def append(x) = "sub #{x}"
end

def go(x, m, *a) = x.send(m, *a)
def one(x, m, a) = x.__send__(m, a)
def all(x, *a) = x.send(*a)

r = Resp.new
name = (ARGV[0] || "method").to_sym
m = one(r, name, :append)
p m.class, m.name, m.arity, m.call(3)
p go(r, name, :append).call(1)
p go(r, name, (ARGV[1] || "pair").to_sym).call(3)
p go(r, name, "pair").call(3, 4)
p all(r, name, :pair).call(5.5, "x")
p one(SubResp.new, name, :append).call(5)
p r.go(name, :append).call(6)
p r.go(name, :hid).call
p r.pub(name, :append).call([7])
p SubResp.new.go((ARGV[1] || "append").to_sym, 8)

begin
  go(r, name, :nope)
rescue NameError => e
  puts e.class, e.message
end
begin
  go(r, name)
rescue ArgumentError => e
  puts e.message
end
begin
  go(r, name, :append, 2)
rescue ArgumentError => e
  puts e.message
end
