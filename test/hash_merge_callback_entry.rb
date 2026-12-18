class Freezer
  def initialize(h, result)
    @h, @result = h, result
  end
  def to_hash
    @h.freeze
    @result
  end
end
[{}, {a: 2}].each do |result|
  h = {a: 1}
  begin
    args = [Freezer.new(h, result)]
    p h.update(*args) { 0 }
  rescue FrozenError
    p :frozen
  end
end

k = [1]
h = {k => 1}
h.update({k => 2}) { k << 2; 3 }
p h.values

class C
  def self.to_hash
    p :convert
    {a: 2}
  end
end
p({a: 1}.merge({}, C) { |_, old, new| old + new })
h = {a: 1}
sources = [{}, C]
p h.update(*sources) { |_, old, new| old + new }

class Other
  def merge(x)
    :other
  end
end
count = 0
[{a: 2}, Other.new].each do |receiver|
  p receiver.merge({a: 1}) { |k, o, v| count += 1; o + v }
end
p count
