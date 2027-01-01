# A present member receives the rest of the path only if it can dig.
Pair = Struct.new(:left, :right)
record = Pair.new(7, [{ x: 12 }])
p record.dig(:right, 0, :x), record.dig(:absent, 0), record.dig(0)
p Pair.new(nil, false).dig(0, :key)
begin
  record.dig(0, :key)
rescue TypeError => error
  p error.message
end
class Target
  def dig(*path)
    path
  end
end
p Pair.new(Target.new, 1).dig(:left, :a, :b)
