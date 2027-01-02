class S
  def initialize(r) = @r = r
  def [](k) = k == 0 ? 7 : @r
  def rules(&b)
    return enum_for(:rules) unless b
    yield "a"
    (self[1] || []).each(&b)
  end
end
p S.new([1]).rules.to_a

s = S.new([2, 3])
p s.rules.to_a
e = s.rules
p e.next, e.next, e.next
seen = []
s.rules { |v| seen << v }
p seen
p S.new(nil).rules.to_a

class Other
  def initialize(items) = @items = items
  def items(flag) = flag ? @items : 7
  def visit(&action)
    return enum_for(:visit) unless action
    yield :start
    items(true).each(&action)
    yield :end
  end
end
p Other.new([4, 5]).visit.to_a
