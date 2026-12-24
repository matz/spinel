# An inspect with a NUL in it is shown whole.
class Nul < StandardError
  def inspect = "a\0b"
end
begin
  raise Nul
rescue => e
  p e
  $stdout.puts e.inspect
  p e.inspect.size
end
