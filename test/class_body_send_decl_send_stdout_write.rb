# The send's puts writes to a $stdout object of the program, whose write runs
# the declaration: Spinel keeps the rewrite.
class Out
  def initialize(k) = (@k = k)
  def write(*s)
    @k.class_eval { attr_accessor :v }
    0
  end
end
class A; end
def send(*a) = (puts "x"; nil)
$stdout = Out.new(A)
class A
  send(:attr_accessor, :v)
end
a = A.new
a.v = 5
$stdout = STDOUT
p a.v
