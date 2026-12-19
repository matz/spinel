class Range
  undef each
end
begin
  p (..3).min((puts :arg; 1))
rescue RangeError => e
  p e.message
end
begin
  p (..3).first((puts :arg; 1))
rescue RangeError => e
  p e.message
end
