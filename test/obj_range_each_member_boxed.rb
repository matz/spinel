# A Range of the program's objects walks its members boxed: a push to the
# member in a branch that does not run does not type it an Array
class V
  include Comparable
  attr_reader :n
  def initialize(n) = @n = n
  def <=>(o) = n <=> o.n
  def succ = V.new(n + 1)
end
r = []
(V.new(1)..V.new(3)).each { |v| v << Struct.new(:a).new(1) if false; r << v.n }
p r
(V.new(1)..V.new(3)).each { |v| v << 1 if ARGV.size > 99; r << v.n * 2 }
p r
(V.new(1)..V.new(2)).each_entry { |v| v << [1] if false; p v.n }
p((V.new(1)..V.new(3)).map { |v| v << 1 if false; v.n })
