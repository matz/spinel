class Range
  undef_method :each
end
def head(*counts)
  (1..3).first(*counts)
end
p head
begin
  p head(1)
rescue => e
  p e.class
end
