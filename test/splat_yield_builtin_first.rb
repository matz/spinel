# A builtin at the first site cannot prove the program's to_a unreachable.
class Pair
  def to_a = [3, 4]
end
class Bad
  def to_a = 1
end
def spread = [*yield]
p spread { [1, 2] }
p spread { Pair.new }
begin
  p spread { Bad.new }
rescue TypeError => e
  p e.message
end
