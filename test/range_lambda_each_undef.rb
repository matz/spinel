f = -> { (1..3).sum(0.0) }
p f.call
class Range; undef each; end
begin
  p f.call
rescue NoMethodError => e
  p e.name
end
