# Two classes of one leaf under two builtins each keep their own
# constants, nested classes and methods.

class String::Report
  LIMIT = 3
  class Line
    def initialize(s) = @s = s
    def to_s = @s
  end
  def initialize = @lines = []
  def add(s) = (@lines << Line.new(s); self)
  def out = @lines.first(LIMIT).map(&:to_s).join(",")
end
class Hash::Report < String::Report
  LIMIT = 1
  def out = super + "|" + @lines.first(LIMIT).map(&:to_s).join(",")
end

r = String::Report.new.add("a").add("b").add("c").add("d")
puts r.out
h = Hash::Report.new.add("x").add("y")
puts h.out
p String::Report::LIMIT, Hash::Report::LIMIT, String::Report::Line.name
p Hash::Report.superclass, Hash::Report.ancestors.first(2)
p h.is_a?(String::Report), r.is_a?(Hash::Report)
p(case h when Hash::Report then :hash when String::Report then :string end)
p(case r when Hash::Report then :hash when String::Report then :string end)
p String.const_defined?(:Report, false), Hash.const_get(:Report, false)::LIMIT
