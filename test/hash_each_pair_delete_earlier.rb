h = [{a: 1, b: 2, c: 3, d: 4}, 1][0]
h.each_pair do |k, v|
  p k, v
  if v == 3
    h.delete(:a)
    h.delete(:b)
  end
end
p h
