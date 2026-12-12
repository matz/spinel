# A boxed String's insert, concat, << and delete given a value that is not
# a String: CRuby's TypeError of the implicit conversion, or the String a
# #to_str answers. The boxed paths read the argument through #to_s, so an
# Array or nil went into the receiver as its text.
class Strish
  def to_str = "Z"
end
xs = [+"ab", ["x"], nil, :sym, 2.5, Strish.new, "cd", 100]
def t(label)
  p [label, yield]
rescue TypeError => e
  p [label, e.class, e.message]
end
s = xs[0]
(1..7).each do |i|
  a = xs[i]
  t(:insert) { s.dup.insert(1, a) }
  t(:concat) { s.dup.concat(a) }
  t(:shovel) { s.dup << a }
  t(:delete) { s.delete(a) } unless a.is_a?(Integer)
end
y = +"q"
y << xs[1] rescue p $!.class
p y
