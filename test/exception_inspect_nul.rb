# An inspect with a NUL in it is shown whole, by each form of p.
class Nul < StandardError
  def inspect = "a\0b"
end
begin
  raise Nul
rescue => e
  p e
  p e, (n = 1)
  p (n += 1), e
  p e, e
  p(*[e, n])
  x = p(e, (n += 1))
  p x.size
  $stdout.puts e.inspect
  p e.inspect.size
end
