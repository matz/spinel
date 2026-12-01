# The class arm of an Enumerable reopening's receiver test, where the
# receiver is one builtin kind at the site (a Symbol after `is_a?(Symbol)`):
# the arm answers that class's own method alone, here one with no value.
module Enumerable
  def as_json(options = nil); raise(NotImplementedError, "pruned: Enumerable#as_json"); end
end
class Symbol
  def as_json(options = nil); raise(NotImplementedError, "pruned: Symbol#as_json"); end
end
class Pt
  def initialize(x) = @x = x
  def as_json(options = nil) = { "x" => @x }
end
def conv(o)
  if o.is_a?(Symbol)
    v = o.as_json
    p v
  else
    p o.as_json
  end
end
conv(Pt.new(1))
[[1, 2], :sym].each do |o|
  begin
    conv(o)
  rescue NotImplementedError => e
    puts "raised: #{e.message}"
  end
end
