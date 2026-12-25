# `x.method(:puts)` where x may be a class or a module with a singleton method
# of the name: that one, with its block, and Kernel's for any other value.
class L
  def self.puts(*a, &b) = [:l, a, b&.call]
end
class S < L
end
class T < L
  def self.puts(*a) = [:t, super]
end
module M
  def self.puts(*a) = [:m, a]
end
module N
  class L
    def self.puts(*a) = [:nl, a]
    def self.format(*a) = [:nf, a]
  end
end
module E
  def puts(*a) = [:e, a, block_given?]
end
class X
  extend E
end
class I
  def self.puts(*a) = [:i_class, a]
  def puts(*a) = [:i, a]
end
class Plain
end
[L, S, T, M, N::L, X, I, I.new].each do |v|
  m = v.method(:puts)
  p m.call(1), m.call(2, 3) { 4 }
end
def held(v) = [v, 1][ARGV.size].method(:puts)
p held(S).call { :b }
held(Plain).call("Kernel's, on a class")
held(Plain.new).call("Kernel's, on an object")
held(L.new).call("Kernel's, on an instance of L")
held("text").call("Kernel's, on a String")
p [N::L, L][ARGV.size].method(:format).call("%d", 1)
p [L, N::L][ARGV.size].method(:format).call("%d", 1)
