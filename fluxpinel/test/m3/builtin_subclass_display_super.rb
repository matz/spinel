# The super of a subclass's own inspect or to_s runs the builtin's, which
# does not ask the class again (its elements still do).
class Opts < Hash
  def inspect = "#<Opts #{super}>"
end
puts Opts.new.inspect
o = Opts.new
o[:a] = Opts.new
puts o.inspect, o.to_s, "#{o}"
p [o]

class Lst < Array
  def inspect = "#<Lst #{super}>"
  def to_s = "L(#{super})"
end
l = Lst.new([1, Lst.new([2])])
puts l.inspect, l.to_s, "#{l}"
p l

class A2 < Array; def inspect = "own"; end
p Array.instance_method(:inspect).bind_call(A2.new([1, 2]))
p Hash.instance_method(:inspect).bind_call(Opts.new)
p [A2.new([3])]

class Txt < String
  def inspect = "T" + super
end
p Txt.new("x"), [Txt.new("y")]
