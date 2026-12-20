class Range
  undef each
end
p (1..3).first
begin
  p (1..3).first(1)
rescue NoMethodError => e
  p e.name, e.receiver
end
begin
  p (1..3).first(0)
rescue NoMethodError => e
  p e.name
end
begin
  p (1..3).min(1)
rescue NoMethodError => e
  p e.name
end
begin
  p (1..3).count(2)
rescue NoMethodError => e
  p e.name
end
p (1..3).max(1)
begin
  p (1..3).min(-1)
rescue StandardError => e
  p e.class
end
begin
  p (1..3).first(-1)
rescue StandardError => e
  p e.class
end
r = 1..3
begin
  r.zip([r = 4..6])
rescue NoMethodError => e
  p e.receiver, r
end
