# An alias of a record class's own members or keyword_init?, taken before the
# class defines that method again, keeps the builtin.
S = Struct.new(:x)
class << S
  alias mem members
  def members = [:own] + mem
end
p S.members, S.mem

K = Struct.new(:x, :y, keyword_init: true) do
  class << self
    alias_method :mem, :members
    alias kw keyword_init?
    def members = [:own] + mem
    def keyword_init? = [kw]
  end
end
p K.members, K.mem, K.keyword_init?, K.kw, K.new(x: 1, y: 2).members

class Q < K
  class << self
    alias qm mem
    def mem = [:q] + qm
  end
end
p Q.mem, Q.members

D = Data.define(:x, :y)
class << D
  alias mem members
  def members = [:own] + mem
end
p D.members, D.mem
