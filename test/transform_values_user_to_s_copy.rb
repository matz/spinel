class K
  def to_s = "kk"
end
s = +"ab"
h = { k: s, o: K.new }
r = h.transform_values { |v| v.to_s }
r[:k] << "#"
p s, r[:k].equal?(s)
