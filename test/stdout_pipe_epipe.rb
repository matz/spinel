# A bare puts or print, or a write to STDOUT, whose stdout is a pipe nobody
# reads raises Errno::EPIPE, as CRuby's does, through stdout's buffer too.
# The test runs itself as a child whose stdout is the write end of a pipe
# whose read end is closed, and reports the exit code the child chose.
if ENV["SP_EPIPE_CHILD"]
  mode = ENV["SP_EPIPE_CHILD"]
  begin
    case mode
    when "puts" then 100.times { puts "x" * 1000 }
    when "print" then 100.times { print "y" * 1000 }
    when "write" then STDOUT.write("z" * 100000)
    when "flush" then STDOUT.write("w"); STDOUT.flush
    when "sync" then STDOUT.sync = true; puts "v"
    when "dollar" then 100.times { $stdout.puts "u" * 1000 }
    end
    warn "#{mode}: no EPIPE"
    exit 7
  rescue Errno::EPIPE => e
    exit 3
  end
end

cmd = RUBY_ENGINE == "spinel" ? [$0] : [ENV["RUBY"] || "ruby", $0]
%w[puts print write flush sync dollar].each do |mode|
  r, w = IO.pipe
  r.close   # the reader is gone before the child exists, not racing its first write
  pid = Process.spawn({ "SP_EPIPE_CHILD" => mode }, *cmd, out: w)
  w.close
  Process.wait(pid)
  p [mode, $?.exitstatus, $?.termsig]
end
