# A Method of a builtin taken on an empty Array literal bound no function:
# calling it raised NoMethodError.
def run(f, *v) = f.call(*v)
p run(proc { |x| x }, 1)
m = [].method(:push)
p m.arity, m.owner, m.name
p run(m, 1, 2)
p run([].method(:size)), run([].method(:empty?)), run([].method(:first))
p run([].method(:concat), [1, 2])
p run([].method(:<<), "s")
begin
  run([].method(:size), 3)
rescue ArgumentError => e
  p e.message
end
pu = [].method(:push)
[3, 4].each(&pu)
p pu.call(5)
h = { k: [].method(:push) }
h[:k].call(:x)
p h[:k].call(:y)
# (an empty Array held by a local that elements reach later, through it or
# through another name for it, is typed by them: its Method
# answers for what it holds then, not for a converted copy)
a = []
sz = a.method(:size)
[1, 2].each { |x| a << x }
p sz.call, a
b = []
bs = b.method(:size)
c = b
c << 1
p bs.call, b
