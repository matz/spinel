# method_added sees the installed body, both for a first definition
# and when an earlier conditional arm would otherwise remain selected.
class Other
  def m = :other
  def n = :other
end
class C
  def n = :old
  def self.method_added(name)
    k = ARGV.empty? ? C : Other
    u = name == :m ? k.instance_method(:m) : k.instance_method(:n)
    p name, u.owner, u.arity, u.bind_call(C.new)
  end
  if ARGV.empty?
    def m = :first
  else
    def m(x) = [:second, x]
  end
  unless ARGV.empty?
    def n(x) = x
  else
    def n = :new
  end
end
