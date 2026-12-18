# spinel: defer-refusals
class Range
  def equal?(o) = super(o, &1)
end
begin
  p((1..2).equal?(3))
rescue Exception => e
  p e.class
end
