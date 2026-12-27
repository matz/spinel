# `v&.name? { break }`: nil where v is nil, whatever the name's own answer
# would be.
class Crash
  def parse(argument)
  end
end
p [].first&.fn? { |*| break 9 }
begin
  [3].first&.fn? { |*| break 9 }
rescue NoMethodError => e
  p e.name
end
class Gate
  def open? = yield == 1
  def kind = yield(:sym) && :gate
end
def pick(i) = [Gate.new, nil][i]
p pick(0)&.open? { 1 }, pick(1)&.open? { 1 }, pick(0)&.open? { break :out }, pick(1)&.open? { break :out }
p pick(0)&.kind { |k| break k }, pick(1)&.kind { |k| break k }
