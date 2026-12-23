# A signal or an error while `ruby -` reads its program: no part of the
# program runs alone.
require "fcntl"
require "rbconfig"

# more than a pipe holds: when the write returns, the command is reading
FILL = "# fill\n" * 200_000

def finish(pid)
  deadline = Process.clock_gettime(Process::CLOCK_MONOTONIC) + 30
  until (status = Process.wait2(pid, Process::WNOHANG)&.last)
    Process.kill("KILL", pid) if Process.clock_gettime(Process::CLOCK_MONOTONIC) > deadline
    sleep 0.02
  end
  status
end

# the program comes in two parts: the block writes the first with feed
def run(first, last)
  in_r, in_w = IO.pipe
  out_r, out_w = IO.pipe
  err_r, err_w = IO.pipe
  pid = spawn(RbConfig.ruby, "-", in: in_r, out: out_w, err: err_w)
  out_w.close
  err_w.close
  begin
    yield pid, in_r, -> { in_w.write(first) }
    # with no reader left, a write to an ended command raises EPIPE
    in_r.close
    in_w.write(last)
    in_w.close
  rescue Errno::EPIPE
    # the command has ended
  end
  in_r.close
  status = finish(pid)
  p [out_r.read, err_r.read, status.exitstatus, status.termsig]
ensure
  [in_r, in_w, out_r, out_w, err_r, err_w].each { |io| io&.close }
end

def signal(name, first)
  run(first, "puts 'more'\n") do |pid, _, feed|
    feed.call
    Process.kill(name, pid)
    sleep 0.3
  end
end

signal("INT", "puts 'ran'\n#{FILL}")
signal("INT", "puts 'ran'\n#{FILL}puts 'ha")
signal("TERM", "puts 'ran'\n#{FILL}")
signal("WINCH", "puts 'ran'\n#{FILL}")

# a read that would block waits for the rest of the line. O_NONBLOCK is set
# after spawn, which clears it, and before the first write, so the read that
# finds the pipe empty does not block
run("puts 'ran'\n#{FILL}puts 'ha", "lf'\n") do |_, in_r, feed|
  in_r.fcntl(Fcntl::F_SETFL, in_r.fcntl(Fcntl::F_GETFL) | Fcntl::O_NONBLOCK)
  feed.call
  sleep 0.3
end

# a directory, a file open for writing and a closed stdin
[".", File::NULL, nil].each do |path|
  err_r, err_w = IO.pipe
  input = path ? File.open(path, path == "." ? "r" : "w") : :close
  begin
    status = finish(spawn(RbConfig.ruby, "-", in: input, err: err_w))
    err_w.close
    p [err_r.read, status.exitstatus, status.termsig]
  ensure
    err_r.close
    err_w.close
    input.close if path
  end
end
