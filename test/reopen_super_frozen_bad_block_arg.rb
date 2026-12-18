# spinel: defer-refusals
class Range
  def frozen? = super(&1)
end
begin
  p((1..2).dup.frozen?)
rescue Exception => e
  p e.class
end
begin
  p((1..2).frozen?)
rescue Exception => e
  p e.class
end
