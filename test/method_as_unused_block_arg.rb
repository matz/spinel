# A Method handed as the block of a builtin that leaves it unused, on a value
# of more than one type: the call is the one without it.
def bx(v) = [v, 1][0]
m = 5.method(:+)
a = bx([1, 2])
p a.push(3, &m)
p a.pop(&m), a.shift(1, &m), a.insert(0, 7, &m), a.first(&m), a.take(1, &m), a.include?(7, &m)
b = [1, 2]
p b.push(&m), b.unshift(0, &m), b.append(&m), b.concat([4], &m)
c = [a].map { |v| v }[0]
p c.push(&m), c.unshift(5, &:x), c.push(&nil), c.prepend(&->(x) { x })
begin; c.push(8, &3); rescue TypeError => e; p e.message; end
p c
def f(o, &b) = o.push(&b)
p f(c) { 1 }, f(c, &m), f(c)
