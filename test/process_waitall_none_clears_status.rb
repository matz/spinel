# Process.waitall with no child left sets $? to nil, as CRuby does, even
# after an earlier wait set it.
pid = fork { exit 3 }
Process.wait(pid)
p $?.exitstatus
p Process.waitall
p $?
pid = fork { exit 5 }
r = Process.waitall
p r.map { |pd, st| [pd == pid, st.exitstatus] }, $?.exitstatus
