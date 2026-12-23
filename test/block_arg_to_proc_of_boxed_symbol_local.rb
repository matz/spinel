# `&t.to_proc` of a boxed local that may hold a Symbol, a Proc or a
# Method: the block is what the value converts to, as `&t` takes it
def keep(&b) = (@b = b)
t = :upcase
keep(&t.to_proc)
t = { k: t }.fetch(:k)
p @b.call("aB")
u = :size
u = [u, method(:puts)][0]
p [[1, 2], [3]].map(&u.to_proc)
v = proc { _1 * 2 }
v = [v, :x][0]
p [1, 2].map(&v.to_proc)
w = :x
w = [method(:Integer), w][0]
p ["3", "4"].map(&w.to_proc)
