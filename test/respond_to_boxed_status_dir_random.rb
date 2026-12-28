# respond_to? on a value whose class is found at run time: a Process::Status,
# a Random, a Dir, an Encoding and ENV answered false for all of their own
# methods.
Process.wait(fork { exit 3 })
values = [$?, Random.new(1), Dir.new("."), Encoding::UTF_8, ENV, 1, "s", nil]
names = %i[termsig exitstatus success? signaled? pid to_i rand bytes seed random_number children each_child path
           read close name names dummy? ascii_compatible? fetch key? keys delete store upcase zork]
values.each do |v|
  puts "#{v.class}: #{names.select { |n| v.respond_to?(n) }.join(' ')}"
end

# a guard around the call
def code(status)
  return 128 + status.termsig if status.respond_to?(:termsig) && status.termsig
  status.respond_to?(:exitstatus) ? status.exitstatus : status
end
p code($?), code(7), code("x")
# (the child waits for the signal, or for the end of this process)
r, w = IO.pipe
pid = fork { w.close; r.read }
Process.kill(:TERM, pid)
_, st = Process.wait2(pid)
p code(st)

v = values[1]
p v.respond_to?(:rand), v.respond_to?(:shuffle), v.respond_to?(:class)
v = values[4]
p v.respond_to?(:[]), v.respond_to?(:[]=), v.respond_to?(:push)
