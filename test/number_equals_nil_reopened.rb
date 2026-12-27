# A number compared with a nil asks nil's == where the program gives NilClass
# one, and keeps its truth value; != is the negation.
def int(c) = c ? nil : 5
def five_eq(v) = 5 == v
early = int(true)
some = [5, :a].first
p 5 == early, 5 != early, some == nil, some != early, five_eq(early)   # ahead of the definition: the builtin ==

class NilClass
  def ==(o)
    puts "nil == #{o.inspect}"
    o == 5 ? "yes" : nil
  end
end

def flo(c) = c ? nil : 1.5
def str(c) = c ? nil : "s"
def arr(c) = c ? nil : [1]

p 5 == nil, 5 != nil, 6 == nil, 6 != nil, 1.5 == nil, 1.5 != nil
[true, false].each do |c|
  v = int(c)
  @w = flo(c)
  p 5 == v, 5 != v, 1.5 == v, 1.5 == @w, 1.5 != @w
  p 5 == str(c), 5 != str(c), 5 == arr(c)
  n = int(false)
  p n == v, n != v
  puts "if" if 5 == v
  puts "unless" unless 6 == v
  boxed = [5, "a"].first
  p boxed == nil, boxed != nil, boxed == v, boxed == [v, 1].first
end
p 2**70 == int(true), 2**70 == nil

p five_eq(early)

# what CRuby answers without a call of nil's ==
big = [2**80, :a].first
p some.eql?(nil), some <=> nil, big <=> nil, some.equal?(nil), 5.eql?(early)
p({ some => 1 }[nil], { nil => 1 }[some], [some, nil].uniq.size)

# both sides nil: nil's own == with nil
p int(true) == flo(true)

# a nil literal's own <=>
class NilClass
  def <=>(o) = "cmp #{o.inspect}"
end
none = nil
p nil <=> 3, none <=> "z"
x = (nil <=> [1])
p x
