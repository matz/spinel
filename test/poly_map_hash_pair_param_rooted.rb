# spinel: gc-stress
# A map over a boxed value, an Array at one call and a Hash at another,
# whose block allocates: the pair a Hash's step hands the parameter stays
# live while the block runs.
def nexts(c)
  c.map { |e| (Object.new; e).is_a?(Symbol) ? nil : e }
end
p nexts([:a, 1]), nexts({ a: 1 })
def keep(c) = c.map { |e| (Object.new; [e]) }
p keep({ b: 2 }), keep([3])
