# A send of a name the run decides, ahead of a later def of that name, takes
# the method there at that time: the builtin one before the def, the new one
# after it.
S = Struct.new(:a, :b)
def mem = S.public_send((ARGV.empty? ? :members : :itself))
p mem
nm = ARGV.empty? ? :members : :itself
p S.public_send(nm)
def S.members = [:mine]
p mem
p S.public_send(nm)

class Pt
  def go(n) = send(n)
end
pick = ARGV.empty? ? :tag : :itself
p((Pt.new.go(pick) rescue $!.class))
class Pt
  def tag = :late
end
p Pt.new.go(pick)
