require_relative "arywrap"
class Listy
  def to_ary = [2, 3]
  def to_hash = {x: 1}
end
class Items
  def to_a = [4, 5]
end
a = [1]
h = {a: 2}
p AryWrap.as_array(a).equal?(a), AryWrap.as_hash(h).equal?(h)
p AryWrap.as_array(nil), AryWrap.as_array(5), AryWrap.as_array(h)
p AryWrap.as_array(1..3), AryWrap.as_array(Listy.new), AryWrap.as_array(Items.new)
p AryWrap.as_hash(nil), AryWrap.as_hash([]), AryWrap.as_hash(Listy.new)
begin
  AryWrap.as_hash([1])
rescue TypeError => e
  p e.message
end
class Badly
  def to_ary = "abc"
  def to_hash = 3
end
begin
  AryWrap.as_array(Badly.new)
rescue TypeError => e
  p e.message
end
begin
  AryWrap.as_hash(Badly.new)
rescue TypeError => e
  p e.message
end
class Joins
  def to_ary = [Thread.new { AryWrap.as_array(1) }.value]
end
others = 4.times.map { Thread.new { sleep 0.01 } }
p AryWrap.as_array(Joins.new)
others.each(&:join)
