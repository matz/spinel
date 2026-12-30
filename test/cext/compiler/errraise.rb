require_relative "errraise"
p ReadErrors.load_class
p [ReadErrors.cond_a, ReadErrors.cond_b]
begin
  ReadErrors.eof
rescue EOFError => e
  p e.class, e.message
end
begin
  ReadErrors.missing
rescue LoadError => e
  p e.class, e.message
end
