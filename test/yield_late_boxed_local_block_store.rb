# A local that only settles boxed (its writes read itself back) is yielded
# as that box: what the block stores into it is in the local afterwards
def with_hash
  h = {}
  yield h
  h = (h.is_a?(Array) ? h.itself : h)
  h
end
p(with_hash { |t| t[:a] = 1 })
p(with_hash { |t| t[:b] = "x"; t[:c] = 2 })

def with_dup
  h = {}
  yield h
  h = h.dup
  h
end
p(with_dup { |t| t["k"] = 3 })

def with_array
  a = []
  yield a
  a = a.itself
  a
end
p(with_array { |t| t << 1 << 2 })
