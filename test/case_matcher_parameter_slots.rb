# spinel: needs-rbs-parser
class Bang
  # @rbs (String) -> bool
  def self.===(s)
    s << "!"
    s == "match!"
  end
end

class Positive
  # @rbs (Integer?) -> bool
  def self.===(n)
    !n.nil? && n > 0
  end
end

s = +"match"
p(case s
when Bang then :hit
else :miss
end)
p s
p(case 3
when Positive then :hit
else :miss
end)

class NumericMatcher
  # @rbs (Float?) -> bool
  def ===(value)
    !value.nil? && value > 1.0
  end
end

matcher = NumericMatcher.new
p(case 2.5
when matcher then :hit
else :miss
end)
p(case 0.5
when [matcher, "other"][0] then :hit
else :miss
end)
