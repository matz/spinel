require_relative "aryplus"
class Listy
  def to_ary = [3, 4]
end
a = [1, 2]
p AryPlus.plus(a, [3]), a
p AryPlus.concat(a, a).equal?(a), a
p AryPlus.replace(a, Listy.new).equal?(a), a
p AryPlus.replace(a, a)
p AryPlus.plus(a, Listy.new)
p AryPlus.concat(a, Listy.new)
begin
  AryPlus.plus(a, 5)
rescue TypeError => e
  p e.message
end
begin
  p AryPlus.concat(a.freeze, []).equal?(a)
  AryPlus.concat(a, [1])
rescue FrozenError => e
  p e.class
end
