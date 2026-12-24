h = {q: 1}
begin
  p h.map { |k, v| h[:r] = 1 }
rescue => e
  p e.class
end
p h
h2 = Hash.new { |hh, k| hh[k] = k.to_s }
h2[:q]
begin
  p h2.map { |k, v| h2[:r] = 1 }
rescue => e
  p e.class
end
p h2
