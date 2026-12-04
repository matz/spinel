# An Errno::EPIPE a write to STDOUT raised, left uncaught, ends the program
# by SIGPIPE with no report, as CRuby's does (its at_exit hooks run first);
# an EPIPE from another handle, or raised by the program, is reported and
# exits 1 as any uncaught exception. The test runs itself as a child whose
# stdout is a pipe with its read end closed and whose stderr it reads.
if ENV["SP_EPIPE_EXIT"]
  case ENV["SP_EPIPE_EXIT"]
  when "uncaught" then 100.times { puts "x" * 1000 }
  when "reraise" then begin; 100.times { puts "x" * 1000 }; rescue Errno::EPIPE; raise; end
  when "sync_syswrite" then STDOUT.sync = true; STDOUT.syswrite("x" * 10)
  when "syswrite" then STDOUT.syswrite("y" * 10)
  when "dollar" then 100.times { $stdout.print "z" * 1000 }
  when "flush" then STDOUT.write("w"); STDOUT.flush
  when "at_exit" then at_exit { warn "at_exit ran" }; 100.times { puts "x" * 1000 }
  when "handmade" then STDOUT.sync = true; raise Errno::EPIPE
  when "pipe_end" then r, w = IO.pipe; r.close; w.write("q")
  when "rescued" then begin; 100.times { puts "x" * 1000 }; rescue Errno::EPIPE; end; warn "went on"
  when "reopened" then r2, w2 = IO.pipe; r2.close; STDOUT.reopen(w2); w2.close; 100.times { puts "x" * 1000 }
  when "stderr" then 100.times { STDERR.puts "e" * 1000 }
  end
  exit 0
end

cmd = RUBY_ENGINE == "spinel" ? [$0] : [ENV["RUBY"] || "ruby", $0]
%w[uncaught reraise syswrite sync_syswrite dollar flush at_exit handmade pipe_end rescued reopened stderr].each do |mode|
  r, w = IO.pipe
  r.close   # the reader is gone before the child exists, not racing its first write
  er, ew = IO.pipe
  # the stderr mode's stderr is the unread pipe, its stdout the read one
  pid = mode == "stderr" ? Process.spawn({ "SP_EPIPE_EXIT" => mode }, *cmd, out: ew, err: w)
                         : Process.spawn({ "SP_EPIPE_EXIT" => mode }, *cmd, out: w, err: ew)
  w.close
  ew.close
  err = er.read
  er.close
  Process.wait(pid)
  p [mode, $?.exitstatus, $?.termsig, err.empty? ? :quiet : (err.include?("EPIPE") ? :reported : err.strip)]
end
