# Bytes a bare print or puts leaves in STDOUT's buffer reach the pipe
# before a later STDOUT.write, after STDOUT is reopened onto an IO.pipe
# write end whose sync is false.
save = STDOUT.dup
r, w = IO.pipe
w.sync = false
STDOUT.reopen(w)
print "A"
STDOUT.write "B"
puts "C"
$stdout.write "D"
STDOUT.print "E"
STDOUT.flush
STDOUT.reopen(save)
p r.read_nonblock(100)
p STDOUT.sync
