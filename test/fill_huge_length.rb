# spinel: int64
c = []
n = 9223372036854775807
begin
  p c.fill(0, 1, n)
rescue => e
  p e.class, e.message
end
