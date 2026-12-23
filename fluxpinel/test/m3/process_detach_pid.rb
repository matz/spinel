# Process.detach returns a waiter Thread whose #pid and [:pid] hold the
# child's pid, while ordinary Thread instances do not respond to #pid.
pid = Process.spawn("sh", "-c", "exit 4")
t = Process.detach(pid)
p [t.pid == pid, t[:pid] == pid, t.key?(:pid), t.keys]
p [t.respond_to?(:pid), t.method(:pid).call == pid]
st = t.value
p [st.exitstatus, st.pid == pid, t.pid == pid]

t[:pid] = 999
p [t.pid, t[:pid]]

begin
  t.pid(1)
rescue ArgumentError => e
  p [e.class, e.message]
end

plain = Thread.new { Thread.current[:pid] = 123 }
plain.join
p [plain.respond_to?(:pid), plain[:pid]]
begin
  plain.pid
rescue NoMethodError => e
  p [e.class, e.message]
end

p [t.method(:pid).arity, t.method(:pid).parameters]
p [plain.respond_to?(:pid), (plain.method(:pid) rescue $!.class)]

def Thread.new(*) = 123
pid2 = Process.spawn("sh", "-c", "exit 5")
w = Process.detach(pid2)
p [w.is_a?(Thread), w.pid == pid2, w.method(:pid).arity, w.method(:pid).parameters]
um = w.method(:pid).unbind
p [um.arity, um.parameters, um.bind(w).call == pid2]
p w.value.exitstatus

# Waiter #pid takes precedence over a reopened Thread#pid, while an explicit
# singleton override on the waiter still wins.
class Thread
  def pid = :user_thread_pid
end
p [plain.pid, w.pid == pid2, w.method(:pid).arity, w.method(:pid).parameters]
def w.pid = :singleton_pid
p [w.pid, w.method(:pid).call]
