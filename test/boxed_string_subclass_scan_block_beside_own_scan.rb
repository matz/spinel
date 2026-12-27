# scan with a block on a boxed String subclass instance, where a sibling
# String subclass defines its own scan: the builtin scan runs and answers
# the receiver.
class ScanMark < String
end

class ScanChild < ScanMark
end

m = ScanChild.new("ab")
p m.scan(/(.)/) { |part| part }.equal?(m)
m = { k: m }[:k]
seen = []
r = m.scan(/(.)/) { |part| seen << part }
p seen
p r
m.scan(/b/) { |s| p s }

class ScanOverride < String
  def scan(pattern)
    yield "own"
  end
end
p ScanOverride.new("x").scan(/./) { |v| puts v }
