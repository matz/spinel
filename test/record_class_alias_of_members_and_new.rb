# An alias in a record class's singleton class of `members` or `new`, as of
# `[]`: in `class << S`, in `class << self` of the builder's block and of a
# reopening.
S = Struct.new(:x, :y) do
  class << self
    alias saved []
    alias mem members
    alias make new
    private :mem
    def go = mem
  end
  def sum = x + y
end
p S.saved(1, 2).sum, S.go, S.make(3, 4)
begin
  S.mem
rescue NoMethodError => e
  puts e.message
end
D = Data.define(:q) do
  class << self
    alias mem members
    alias make new
    alias saved []
  end
end
p D.mem, D.make(q: 1), D.saved(2), D.method(:mem).call, D.respond_to?(:mem), D.public_send(:mem)
begin
  S.make(1, 2, 3)
rescue ArgumentError => e
  puts e.message
end
begin
  D.mem(1)
rescue ArgumentError => e
  puts e.message
end
class T < S; end
p T.make(1, 2), [S, D].map { |k| k.make(*([5] * k.members.size)) }
R = Struct.new(:a)
class << R
  alias fields members
  alias build new
end
p R.fields, R.build(2).a
class Q < Struct.new(:z); end
E2 = Struct.new(:k)
class E2
  class << self
    alias saved []
    alias mem members
  end
end
p E2.saved(1).k, E2.mem
