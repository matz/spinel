# The send prints its argument array, and Array#to_s runs each element's
# inspect, here the program's Symbol#inspect, which runs the declaration:
# Spinel keeps the rewrite. (The print goes to the null device.)
class Runner
  def initialize(k)
    @k = k
  end
  def run
    @k.class_eval { attr_accessor :v }
  end
end
class A
  $runner = Runner.new(A)
end
class Symbol
  def inspect
    $runner.run
    "s"
  end
end
def send(*a)
  print a
  nil
end
$stdout = File.open(File::NULL, "w")
class A
  send(:attr_accessor, :v)
end
$stdout = STDOUT
a = A.new
a.v = 5
p a.v
