def cut(a)
  a.pop
  nil
end
v = 7
u = 8
k = []
k << v
k << u
cut(k)
p k
p method(:cut).arity
