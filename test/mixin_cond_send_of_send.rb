# A send of a send by a literal name in a class with `include M if cond` of a
# module's send, __send__ or public_send: until the include runs the method
# behind its copies is the builtin send, which re-sends the other arguments
# by that name; after, the module's. Each shape with the condition false (F)
# and true (T).
module M
  def send(*a, **k, &b) = [:m, a, k, b ? b.call : nil]
  def public_send(*a) = [:mp, a]
end
class F; def x(v = 1) = v; def kx(k: 0) = k; def bx = yield; private def pv = :pv; include M if ARGV.size > 3; end
class T; def x(v = 1) = v; include M if ARGV.empty?; end
[F.new, T.new].each do |o|
  p o.send(:send, :x, 2)
  p o.send("send", :x)
  p o.__send__(:send, :x, 3)
  p o.send(:public_send, :x, 4)
  p o.public_send(:send, :x, 5)
end
f = F.new
p f.send(:send, :kx, k: 6)
p f.send(:send, :bx) { 7 }
p f.send(:send, :send, :x, 8)
p f.send(:send, :pv)
p((f.public_send(:public_send, :pv) rescue $!.class))

# A module of __send__ alone: a send it names is the builtin's.
module N; def __send__(*a) = :n; end
class G; def x(v = 1) = v; def kx(k: 0) = k; def bx = yield; private def pv = :pv; include N if ARGV.size > 3; end
g = G.new
p g.__send__(:send, :class)
p g.__send__(:send, :x, 9)
p g.__send__(:public_send, :x, 10)
p g.__send__(:send, :kx, k: 11)
p(g.__send__(:send, :bx) { 12 })
p g.__send__(:send, :pv)
p((g.__send__(:public_send, :pv) rescue $!.class))
p g.__send__(:__send__, :send, :x)
