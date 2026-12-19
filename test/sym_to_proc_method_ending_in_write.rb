def first_name(names)
  x = names.first
end
s = first_name([:to_s])
p [1, 2].map(&s)
p [3].map(&first_name([:to_s]))
def pick(h)
  @last = h[:m]
end
p %w[a b].map(&pick({ m: :upcase }))
