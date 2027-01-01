# The pair Process.wait2 answers is an Integer and a Process::Status.
def ended(status) = status.signaled? ? 128 + status.termsig : status.exitstatus

pid = Process.spawn("exit 3")
got, status = Process.wait2(pid)
p got == pid
p ended(status)

pid = Process.spawn("kill -9 $$")
_, status = Process.waitpid2(pid)
p ended(status)

# through a variable
pid = Process.spawn("exit 5")
pair = Process.wait2(pid)
got, status = pair
p got == pid
p status.exitstatus
p pair.length

# with WNOHANG the answer is nil while the child runs
reader, writer = IO.pipe
pid = Process.spawn("read line; exit 4", in: reader)
reader.close
early, none = Process.wait2(pid, Process::WNOHANG)
writer.close
p early
p none
p none.nil?
loop do
  if (found = Process.wait2(pid, Process::WNOHANG))
    got, status = found
    p got == pid
    p ended(status)
    break
  end
  sleep 0.01
end

# a name that holds something else as well
other = [1, "two"]
one, two = other
p one, two
pid = Process.spawn("exit 6")
other = Process.wait2(pid)
_, two = other
p two.exitstatus

# a pair something else can change is not typed from the call
def change(list) = list[1] = "changed"

def stored
  pair = Process.wait2(Process.spawn("exit 7"))
  pair[1] = "stored"
  _, second = pair
  second
end

def aliased
  pair = Process.wait2(Process.spawn("exit 7"))
  same = pair
  same[1] = "aliased"
  _, second = pair
  second
end

def passed
  pair = Process.wait2(Process.spawn("exit 7"))
  change(pair)
  _, second = pair
  second
end

def chained
  same = (pair = Process.wait2(Process.spawn("exit 7")))
  same[1] = "chained"
  _, second = pair
  second
end

def in_a_block
  pair = Process.wait2(Process.spawn("exit 7"))
  1.times { pair[1] = "in a block" }
  _, second = pair
  second
end

def rewritten
  pair = Process.wait2(Process.spawn("exit 7"))
  pair &&= [1, "rewritten"]
  _, second = pair
  second
end

def in_a_proc
  pair = Process.wait2(Process.spawn("exit 7"))
  change_it = proc { pair = [1, "in a proc"] }
  change_it.call
  _, second = pair
  second
end

class Runner
  def self.in_a_defined_method
    pair = Process.wait2(Process.spawn("exit 7"))
    define_method(:change_it) { pair = [1, "in a defined method"] }
    new.change_it
    _, second = pair
    second
  end
end
p stored, aliased, passed, chained, in_a_block, rewritten
p in_a_proc, Runner.in_a_defined_method
