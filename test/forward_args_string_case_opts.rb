# A String subclass's guarded case mappings and edits, forwarded from calls of differing counts
class K < String
  def upcase(...) = to_str.upcase(...)
  def capitalize(...) = to_str.capitalize(...)
  def downcase!(...) = super
  def chomp(...) = super
  def delete_prefix(...) = super
end

def t = (p yield) rescue p($!.message)
t { K.new("aB").upcase }
t { K.new("aB").upcase(:ascii, :x) }
t { K.new("aB").upcase(1) }
t { K.new("aB").capitalize(:fold) }
t { K.new("aB").downcase! }
t { K.new("aB").downcase!(nil) }
t { a = [:turkic]; K.new("aBI").upcase(*a) }

xs = [K.new("ab"), 5]
p xs[0].chomp, xs[0].chomp("b")
p [K.new("a\n")].map(&:chomp)
p K.new("ab").chomp("b"), K.new("ab").delete_prefix("a")

class K2 < K
  def chomp(...) = [:k2, super]
end
p K2.new("ab").chomp, K2.new("ab").chomp("b")

module M
  def chomp(*a) = [:m, super]
end
class K3 < String
  def chomp(...) = super
  prepend M
end
p K3.new("ab").chomp, K3.new("ab").chomp("b")

def cut(a, &blk) = "aabb".squeeze(*a, &blk)
p cut(["a"]), cut([]) { }
