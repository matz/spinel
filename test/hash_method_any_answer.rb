# A #hash the program defines is the hash table's whatever it answers:
# one that never runs, under a condition in a Data class's ==, leaves the
# member hash, and one answering true, a String or a Symbol raises
# CRuby's TypeError.
ED = Data.define(:n) do
  def ==(o)
    def hash = true unless ARGV.size < 100
    false
  end
end
e = ED.new(n: 1)
f = ED.new(n: 1)
p e.eql?(f), { e => 1 }[f], [e, f].uniq.size, e == f
T = Struct.new(:n) do
  def hash = true
end
begin; p({T.new(1) => 1}); rescue TypeError => x; p x.message; end
class K
  def initialize(n) = @n = n
  attr_reader :n
  def eql?(o) = n == o.n
  def hash = "s#{@n}"
end
begin; p({K.new(1) => 1}.size); rescue TypeError => e; p e.message; end
begin; p [K.new(1), K.new(1)].uniq.size; rescue TypeError => e; p e.message; end
class J
  def hash = :sym
end
begin; p({J.new => 1}.size); rescue TypeError => e; p e.message; end
S = Struct.new(:a) do
  def hash = 1.5
end
p({S.new(1) => 2}[S.new(1)])
D = Data.define(:a) do
  def hash = (ARGV.empty? ? 3 : "x")
end
p({D.new(1) => 2}[D.new(1)])
