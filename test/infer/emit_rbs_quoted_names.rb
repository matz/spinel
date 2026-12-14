# --emit-rbs writes a method name RBS cannot spell bare quoted (def `foo-bar`:),
# which rbs and --rbs read back, and an operator or a name=, ? or ! bare.
class N
  define_method(:"foo-bar") { 1 }
  define_method(:"9lives") { |x| x * 9 }
  def <=>(o) = 0
  def size=(v)
    @size = v
  end
  def ok? = true
end
n = N.new
p n.send(:"foo-bar")
p n.send(:"9lives", 2)
p(n <=> n)
p(n.size = 3)
p n.ok?
