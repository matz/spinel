# a for's variable that holds a Symbol, given as a block
class Keep
  def initialize = @l = []
  def add(&b) = @l << b
  def run(v) = @l.map { |q| q.call(v) }
end
def m(x, &b) = b.call(x)
syms = [:upcase, :size]
ps = []
for s in syms
  ps << proc(&s)
end
p ps.map { |q| q.call("ab") }
for s in [:upcase, :size]
  p m("ab", &s), %w[a b].map(&s)
end
k = Keep.new
for t in syms
  k.add(&t)
  k.add(&t.to_proc)
end
p k.run("ab")
def go(l)
  o = []
  for q in l
    o << proc(&q) << q.to_proc
  end
  o.map { |z| z.call("zz") }
end
p go([:upcase, :size]), go([:reverse])
for f in [:upcase, proc { |x| x * 2 }, "k".method(:+)]
  p m("ab", &f)
end
