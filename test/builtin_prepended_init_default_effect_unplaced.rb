# A default with an effect of an initialize prepended to a builtin that the
# new cannot run in its place (a block, a read of the rest) runs as the
# program's initialize does.
$log = []
module O
  def initialize(capacity: ($log << [1].map { |e| e + 1 }; 0))
    super
  end
end
Hash.prepend(O)
p Hash.new
p $log
module P
  def initialize(*a, k: ($log << a.size; 0))
    super(*a)
  end
end
Array.prepend(P)
p Array.new(2, 0)
p $log
