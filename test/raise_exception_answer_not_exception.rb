# A raise whose class or object answers `exception` with no exception: the
# TypeError says "exception object expected"; an operand that is no
# exception class nor object says "exception class/object expected".
class B < StandardError
  def self.exception(*a)
  end
end
class O
  def exception(*a) = 5
end
begin
  raise B, "bb"
rescue TypeError => e
  p e.message
end
begin
  raise B
rescue TypeError => e
  p e.message
end
begin
  raise O.new
rescue TypeError => e
  p e.message
end
begin
  raise B.exception("x")
rescue TypeError => e
  p e.message
end
begin
  raise 5
rescue TypeError => e
  p e.message
end
