# Closing a standard stream closes the handle, as CRuby does: the handle reads
# as closed, every operation on it raises IOError, and a later reopen gives it
# a stream again. The process's descriptor itself stays open (CRuby keeps 0, 1
# and 2), so the runtime's own stream is untouched and a reopen can take it
# back. A shell's `echo x >&-` relies on the first: the builtin's write must
# fail, not print x. The report goes through a copy of stdout taken first.
rep = $stdout.dup
rep.sync = true
$stdout.close
rep.puts "closed? #{$stdout.closed?} #{STDOUT.closed?}"
begin; puts "x"; rescue IOError => e; rep.puts "puts: #{e.message}"; end
begin; STDOUT.fileno; rescue IOError => e; rep.puts "fileno: #{e.message}"; end
begin; print "x"; rescue IOError => e; rep.puts "print: #{e.message}"; end
begin; $stdout.write "x"; rescue IOError => e; rep.puts "write: #{e.message}"; end
begin; $stdout.flush; rescue IOError => e; rep.puts "flush: #{e.message}"; end
begin; $stdout.sync = true; rescue IOError => e; rep.puts "sync=: #{e.message}"; end
rep.puts "closing again: #{$stdout.close.inspect}"
# a reopen that fails leaves it closed
begin; $stdout.reopen(File::NULL, "zz"); rescue ArgumentError => e; rep.puts "bad mode: #{e.message}"; end
begin; $stdout.reopen("/nonexistent-dir/x", "w"); rescue SystemCallError => e; rep.puts "bad path: #{e.class}"; end
rep.puts "still closed? #{$stdout.closed?}"
begin; puts "x"; rescue IOError => e; rep.puts "puts: #{e.message}"; end
$stdout.reopen(File::NULL, "w")
rep.puts "reopened: closed? #{$stdout.closed?}"
print "into the null device\n"
puts "and this too"
rep.puts "printed after the reopen"
$stdin.close
rep.puts "stdin closed? #{$stdin.closed?}"
begin; $stdin.gets; rescue IOError => e; rep.puts "gets: #{e.message}"; end
# stderr closes the same way
$stderr.close
rep.puts "stderr closed? #{STDERR.closed?}"
begin; $stderr.puts "lost"; rescue IOError => e; rep.puts "puts: #{e.message}"; end
