# A forked child that ends with an exception nothing rescued runs its at_exit
# hooks first and reports the exception after them, as the main program does:
# a hook that ends the child by the signal of an Interrupt leaves nothing
# printed, and a hook that only writes comes before the report.
def child
  r, w = IO.pipe
  pid = fork do
    r.close
    $stderr.reopen(w)
    yield
  end
  w.close
  Process.wait(pid)
  [r.read, $?.termsig, $?.exitstatus]
end

p child {
  at_exit do
    if $!.is_a?(Interrupt)
      $stderr.puts "hook: #{$!.class}"
      trap('INT', 'SYSTEM_DEFAULT')
      Process.kill('INT', Process.pid)
      sleep
    end
  end
  raise Interrupt
}

out, sig, st = child {
  at_exit { $stderr.puts "hook: #{$!.class}" }
  raise "boom"
}
p out.lines.first, out.include?("boom (RuntimeError)"), sig, st
