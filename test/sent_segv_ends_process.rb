# A SIGSEGV or SIGBUS a process sends is no fault: the process ends by the
# signal, as with no handler. The fault handler took it for one and returned,
# and since nothing faulted again the process went on running.
def self_kill(sig)
  pid = fork do
    Process.kill(sig, Process.pid)
    sleep 0.2
    puts "#{sig}: still running"
  end
  Process.wait(pid)
  p [sig, $?.signaled?, $?.termsig == Signal.list[sig.to_s]]
end

self_kill(:SEGV)
self_kill(:BUS)
