# A method defined after its name was first called runs from the next
# statement that runs code, whatever brings the earlier caller back: a call,
# a kept proc, a loop's next round, a retry, a thread, a signal, an
# enumerator's next step, an exit handler.
class Kit
  def tag = "one"
  def self.[](x) = new(x)
  def initialize(x = 0) = @x = x
  def show = "a#{@x}"
end
def pick = "none"

# a constant's value, before and after the versions that follow it
class Kit; def show = "b#{@x}"; end
MADE = Kit[1]
puts MADE.show
class Kit; def show = "c#{@x}"; def initialize_copy(o) = @x = 100; end
puts MADE.show, MADE.dup.show

# callers kept from before pick's next versions
KEPT = proc { pick }
STEPS = Enumerator.new { |y| loop { y << pick } }
ASK = Queue.new
ANSWER = Queue.new
WORKER = Thread.new { 3.times { ASK.pop; ANSWER << pick } }
$caught = []
trap("USR1") { $caught << pick }
at_exit { puts "exit #{pick}" }
def round
  Process.kill("USR1", Process.pid)
  sleep 0.05
  ASK << 1
  puts [KEPT.call, STEPS.next, ANSWER.pop, $caught.last].join(" ")
end
round
def pick = Kit.new.tag
round
class Kit; def tag = "two"; end
round
WORKER.join

# a def the loop's earlier statement calls on its next round
i = 0
while i < 3
  puts later if i > 0
  if i == 0
    def later = "later " + Kit.new.tag
  else
    class Kit; def tag = "three"; end
  end
  i += 1
end

# ... and a retried body's
n = 0
begin
  puts again if n > 0
  n += 1
  if n < 3
    def again = "again " + Kit.new.tag
    raise "once more"
  end
rescue RuntimeError
  class Kit; def tag = "four"; end
  retry
end
class Kit; def tag = "five"; end
