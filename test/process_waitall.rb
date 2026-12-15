# Process.waitall waits for every child and answers [pid, status] pairs
# ([] with none), with $? the last one's.
p Process.waitall
pids = 3.times.map { |i| fork { sleep 0.05 * (3 - i); exit i } }
res = Process.waitall
p res.size, res.map { |pid, st| [pids.index(pid), st.exitstatus] }.sort
p $?.pid == res.last[0], $?.exitstatus == res.last[1].exitstatus
p res.map { |pid, st| [st.class, st.success?] }.partition(&:last).map(&:size)
p Process.respond_to?(:waitall)
