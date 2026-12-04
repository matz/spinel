# A Struct's or Data's own initialize whose parameter stays boxed hands
# super the Integer its arithmetic answers, into a member that holds
# Integers only.
S = Struct.new(:a) do
  def initialize(a) = super(a + 1)
end
class T < S
  def initialize(a) = super(a.to_i * 10)
end
p T.new(3)
p T.new(4).a + 1

P = Data.define(:a) do
  def initialize(a:) = super(a: a + 1)
end
class R < P
  def initialize(a:) = super(a: a.to_i * 10)
end
p R.new(a: 3)
p R.new(5).a * 2

F = Data.define(:x) do
  def initialize(x:) = super(x: x * 0.5)
end
class G < F
  def initialize(x:) = super(x: x.to_f + 1)
end
p G.new(x: 3)
