# A Method of a builtin taken on an empty Array literal, or on a variable that
# only ever holds one, bound no function: calling it raised NoMethodError.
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
a = []
pu = a.method(:push)
[3, 4].each(&pu)
"ab".each_char(&pu)
p a
@log = []
def note(x) = @log.method(:push).call(x)
note(:a); note(:b)
p @log
b = []
add = b.method(:unshift)
p run(add, 9), b
