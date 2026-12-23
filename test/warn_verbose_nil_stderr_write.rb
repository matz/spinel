# With $VERBOSE nil, warn runs no to_s, also where $stderr is an object with
# its own write; the argument expressions still run.
class Sink
  def write(*a) = $stdout.print("sink: ", *a)
end
class Loud
  def to_s = (puts "to_s ran"; "Loud")
end
class Broken
  def to_s = raise("not called")
end
def arg = (puts "arg ran"; Loud.new)

$stderr = Sink.new
$VERBOSE = nil
warn Loud.new
warn Broken.new, arg
warn [Loud.new, [Broken.new]]
p warn(Broken.new)
$VERBOSE = false
warn Loud.new
