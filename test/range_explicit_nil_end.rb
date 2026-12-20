class Range; def each; yield 9; end; end
begin
  p (1..nil).to_a
rescue => e
  p e.class
end
