# A MatchData held in a slot that also holds other kinds (a poly ivar) is
# still a MatchData to is_a?, kind_of? and ===, as its #class says.
class Box
  def initialize(o); @o = o; end
  def kind?(cls); @o.is_a?(cls); end
  def kind2?(cls); @o.kind_of?(cls); end
  def ceq?(cls); cls === @o; end
  def cls; @o.class; end
end
m = "abc".match(/b/)
b = Box.new(m)
p b.cls
p b.kind?(MatchData)
p b.kind2?(MatchData)
p b.ceq?(MatchData)
p b.kind?(Object)
p b.kind?(Regexp)
p Box.new("s").kind?(MatchData)
p Box.new(/re/).kind?(Regexp)
p Box.new(1..2).kind?(Range)
r = case m
    when String then :string
    when MatchData then :matchdata
    end
p r
