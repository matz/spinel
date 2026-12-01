# A SignalException nothing rescued ends the process by its signal and
# prints nothing, as CRuby's does (error_handle: no message when exiting by
# signal), whichever signal it names, by name or by number; an Interrupt,
# being its own class, prints its line and ends by SIGINT. The children are
# forked so the parent can read what each printed and how it ended.
def ends_with(&body)
  r, w = IO.pipe
  pid = fork do
    r.close
    $stderr.reopen(w)
    $stdout.reopen(w)
    body.call
  end
  w.close
  Process.wait(pid)
  out = r.read
  # the signal by its name: the numbers differ between systems (USR1 is 10 on
  # Linux, 30 on macOS and the BSDs)
  [out.empty? ? :quiet : (out.include?("Interrupt (Interrupt)") ? :interrupt_line : out.lines.first.chomp), $?.termsig && Signal.signame($?.termsig), $?.exitstatus]
end

p ends_with { raise SignalException, "TERM" }
p ends_with { raise SignalException, "SIGTERM" }
p ends_with { raise SignalException, "HUP" }
p ends_with { raise SignalException, Signal.list["USR1"] }
p ends_with { raise SignalException.new("INT") }
p ends_with { raise Interrupt }
p ends_with { Process.kill("TERM", Process.pid); sleep 2 }
p ends_with { trap("TERM") { raise SignalException, "TERM" }; Process.kill("TERM", Process.pid); sleep 2 }
