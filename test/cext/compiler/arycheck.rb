require_relative "arycheck"
class Listy
  def to_ary = [3]
  def to_hash = {a: 1}
end
class Badly
  def to_ary = 3
  def to_hash = nil
end
a = [1]
h = {a: 2}
p AryCheck.as_array(a).equal?(a), AryCheck.as_hash(h).equal?(h)
p AryCheck.as_array(nil), AryCheck.as_hash(5)
p AryCheck.as_array(Listy.new), AryCheck.as_hash(Listy.new)
p AryCheck.as_hash(Badly.new)
begin
  AryCheck.as_array(Badly.new)
rescue TypeError => e
  p e.message
end
