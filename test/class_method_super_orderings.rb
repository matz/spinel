# A super in a class method of a name that Module or Object answers reaches theirs: the orderings, object_id,
# instance_variables and display.
class K
  def self.<(o) = o == :any || super
  def self.<=(o) = [:le, super]
  def self.>(o) = [:gt, super]
  def self.>=(o) = [:ge, super]
  def self.<=>(o) = [:cmp, super]
end
class L < K; end
class N; end
p K < :any, K < Object, L < K, K < L, K < N, L <= K, K > L, K >= K, K <=> L, L <=> K, K <=> N, N < Object, N <=> Object
[K, L, N].each { |k| p k < Object }
begin; K < 3; rescue TypeError; puts $!.message; end
begin; K <= 3; rescue TypeError; puts $!.message; end
p K <=> 3
module Ord
  def self.<(o) = [:m, super]
  def self.<=>(o) = super || :none
end
class S
  include Ord
  def self.<(o) = [:k, super]
end
class T < S
  def self.<(o) = [:l, super]
end
class U; end
p Ord < S, Ord <=> S, Ord <=> U, S < Ord, T < S, T < Ord
V = [S, U][ARGV.size]
p((V < Object), U < S)
def r(k, o) = k < o
p r(S, Object), r(U, Object), r(T, S)
p [T, U].map { |k| k <=> S }
x = [Object, 3][ARGV.size]
p S < x
class I
  @iv = 3
  def self.object_id
    $asked = 1
    super
  end
  def self.zz = object_id
  def self.instance_variables = super + [:@more]
  def self.display
    print "<"
    super
    puts ">"
  end
end
class J < I; end
p I.object_id == I.zz, I.object_id != J.object_id, $asked, I.object_id.class
p I.instance_variables, J.instance_variables
I.display
J.display
class W
  @iv = 3
  def self.names = instance_variables + [:@more]
  def self.run(&b) = [:own, b.call]
end
p W.names, W.run { @iv }
