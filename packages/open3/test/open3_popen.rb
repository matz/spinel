# Open3.popen3, popen2 and popen2e: the child's streams are pipes the
# parent holds while the child runs, and wait_thr is the Thread that
# Process.detach answers, whose value is the Process::Status. The block
# form yields them, closes the pipes and joins the thread, and answers
# the block's value. An env Hash first and the options of Process.spawn
# go through as in CRuby.
require "open3"

stdin, stdout, stderr, wait_thr = Open3.popen3("sh", "-c", "read x; echo got $x; echo warn >&2; exit 3")
stdin.puts "hello"
stdin.close
p stdout.read
p stderr.read
st = wait_thr.value
p [wait_thr.pid == st.pid, st.exitstatus]
stdout.close
stderr.close

r = Open3.popen3("cat") do |i, o, e, t|
  i.write "abc"
  i.close
  [o.read, e.read, t.value.success?, t.alive?]
end
p r

out, st = Open3.popen2("tr", "a-z", "A-Z") do |i, o, t|
  i.print "mixed Case\n"
  i.close
  [o.read, t.value]
end
p out
p st.success?

Open3.popen2e("sh", "-c", "echo out; echo err >&2") do |i, oe, t|
  i.close
  p oe.read.lines.sort
  p t.value.exitstatus
end

# an env Hash first, and an option of Process.spawn
Open3.popen3({"POPEN_X" => "42"}, "sh", "-c", "echo $POPEN_X; pwd", chdir: "/") do |i, o, e, t|
  i.close
  p o.read.lines.map(&:chomp)
  p e.read
  t.join
end

# a closed pipe is left alone by the block form
Open3.popen2("true") do |i, o, t|
  i.close
  o.close
  p t.value.success?
end

# a command that does not exist raises in the parent, as Process.spawn does
begin
  Open3.popen3("no_such_command_here_xyz")
rescue Errno::ENOENT => e
  p e.class
end
