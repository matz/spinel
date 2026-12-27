# A Method of a Data or a Struct class's builtin ==, eql? or hash compares
# the members, as Data#== and Struct#== do, and names Data or Struct its
# owner; a program's == that calls super reaches the same.
Pt = Data.define(:name, :tags)
a = Pt.new("a", [1, 2])
b = Pt.new("a", [1, 2])
p a == b, a.method(:==).call(b), a.method(:eql?).call(b), a.method(:hash).call == b.hash
p a.method(:==).owner, a.method(:==).call(Pt.new("a", [3]))
S = Struct.new(:t)
s = S.new([1])
p s.method(:==).call(S.new([1])), s.method(:==).owner, s.method(:eql?).call(S.new([1.0]))
T = Struct.new(:n) do
  def ==(o) = (print "t "; super)
end
p T.new(1) == T.new(1), T.new(1) == T.new(2)
