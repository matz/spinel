p (1..3).sort
class Range
  undef each
end
r = 1..3
p r.first
begin
  p r.sort
rescue NoMethodError => e
  p e.name, e.receiver == r
end
