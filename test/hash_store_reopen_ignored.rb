class Hash
  def store(k, v) = :store
end
h = {a: 1}
p h.store(:b, 2)
p h
