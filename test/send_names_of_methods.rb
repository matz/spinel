# A send whose name comes out of a list of the receiver's methods, in a
# program that spells none of them as a literal: the send was refused as one
# with a run-time name.
class St
  attr_accessor :a, :b
  def c=(v)
    @c = v
  end
  def c = @c
end
s = St.new
s.methods.grep(/\w=$/).sort.each { |m| s.send(m, 1) }
p s.a, s.b, s.c
