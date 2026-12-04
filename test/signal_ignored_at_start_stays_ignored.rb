# A signal the process starts with ignored (nohup, a job a shell runs in the
# background) stays ignored: SIGINT raises no Interrupt, SIGPIPE leaves a
# write to a closed pipe raising EPIPE, and the first trap of such a signal
# answers "IGNORE" as its previous handler. The test runs itself as a child
# that a shell starts with the signals ignored, and once more as one that
# starts with none ignored.
if ENV["SP_IGN_CHILD"]
  begin
    Process.kill("INT", Process.pid)
    sleep 0.2
    puts "INT stays ignored"
  rescue Interrupt
    puts "INT raised Interrupt"
  end
  r, w = IO.pipe
  r.close
  begin
    w.write("x")
    puts "write to a closed pipe answered"
  rescue Errno::EPIPE
    puts "write to a closed pipe raised EPIPE"
  end
  %w[INT HUP TERM USR1 PIPE QUIT].each do |s|
    puts "#{s}: #{trap(s, "DEFAULT").inspect}"
  end
  # the handler put back raises as an untrapped signal does
  begin
    Process.kill("INT", Process.pid)
    sleep 0.2
    puts "INT ignored after DEFAULT"
  rescue Interrupt
    puts "INT raised Interrupt after DEFAULT"
  end
  $stdout.flush
  exit 0
end

cmd = RUBY_ENGINE == "spinel" ? [$0] : [ENV["RUBY"] || "ruby", $0]
[["IGNORED", "trap '' INT HUP TERM USR1 PIPE QUIT; exec \"$@\""], ["NONE", "exec \"$@\""]].each do |label, script|
  puts "-- #{label}"
  $stdout.flush
  pid = Process.spawn({ "SP_IGN_CHILD" => "1" }, "sh", "-c", script, "sh", *cmd)
  Process.wait(pid)
  p $?.success?
end
