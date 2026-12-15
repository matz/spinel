# The keyword and optional defaults of an initialize prepended to a builtin
# that make a local of their own run at its new, the local the default's own.
$log = []
module O
  def initialize(capacity: (x = 5; $log << x; 0))
    super
  end
end
String.prepend(O)
s = String.new
p s, $log

module H
  def initialize(d = nil, capacity: (x = 6; $log << x; 0)) = super
end
Hash.prepend(H)
h = Hash.new(3)
p h[:x], $log

module A
  def initialize(*a, k: (y = 7; z = y + 1; $log << z; 1))
    super(*a)
  end
end
Array.prepend(A)
p Array.new(2, :q), $log

x = :outer
s2 = String.new
p x, s2, $log
def build
  x = 10
  t = String.new
  [x, t]
end
p build, $log
