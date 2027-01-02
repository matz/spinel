# the Integers a Process::Status answers through &.
p $?&.pid, $?&.to_i, $?&.exitstatus
p $?&.pid.to_i, $?&.success?, $?&.to_s, $?&.exited?
system("exit 3")
p $?&.pid.to_i > 0, $?&.to_i, $?&.exitstatus, $?&.termsig
x = $?&.pid
p x == $?.pid, x.to_i > 0, (x || 0) > 0, x.to_f > 0
p $?&.exitstatus.to_i + 1, $?&.success?, $?&.exited?, $?&.signaled?
def status(any) = any ? $? : nil
def pid(s) = s&.pid
p pid(status(true)) == $?.pid, pid(status(false))
s = status(false)
p s&.to_i, s&.pid.nil?, s&.to_i.to_i, (s&.pid || :none)
p [status(true), status(false)].map { |t| t&.exitstatus }
p "#{status(true)&.to_i} #{status(false)&.to_i}"
v = status(true)
p v.to_i, v.to_i + 1, [v, 2.7, "5"].map { |e| e.to_i }, v.send(:to_i)
