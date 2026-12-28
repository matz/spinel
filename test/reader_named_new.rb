# A Struct member or an attr_reader named `new`, read off a value whose class
# only the run knows: the reader answers, and a Class value still constructs.
Edit = Struct.new(:line, :old, :new)
undo = []
undo << Edit.new(1, "a", "b") << Edit.new(2, "c", nil)
e = undo.pop
p e.new, e.old
p undo.pop.new
undo << Edit.new(3, "x", 5)
undo.each { |u| p u.new }
p undo.map(&:new)
undo[0].new = 6
p undo[0].new, undo[0].to_a
class Diff
  attr_reader :new
  def initialize(n) = @new = n
end
mix = [Diff.new([1]), Edit.new(4, "p", "q"), Diff]
p mix[0].new, mix[1].new
p mix[2].new(7).new
[Diff, Edit].each { |k| p k.new(1).class }
p [mix[1], nil].compact[0].new
def last(a) = a[-1]
p last([1, Diff.new(:s)]).new
begin
  last([Diff.new(1), 3]).new
rescue NoMethodError => x
  p x.name
end
p mix[0]&.new
