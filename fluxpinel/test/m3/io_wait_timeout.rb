# IO::READABLE, IO::PRIORITY, IO::WRITABLE, IO#timeout= and IO#wait(events, timeout) / modes.
p [IO::READABLE, IO::PRIORITY, IO::WRITABLE]

r, w = IO.pipe

# IO#timeout and IO#timeout=
p r.timeout
p (r.timeout = 0.01), r.timeout
p r.public_send(:timeout=, 0.02).equal?(r), r.timeout
p r.send(:timeout=, 0.03).equal?(r), r.timeout
p r.wait_readable
p r.wait(IO::READABLE, nil)
p (r.timeout = false), r.timeout
p (r.timeout = nil), r.timeout

# IO#wait with event mask and timeout
p r.wait(IO::READABLE, 0)
p r.wait(IO::PRIORITY, 0)
p r.wait(IO::READABLE | IO::PRIORITY, 0)
p w.wait(IO::WRITABLE, 0)
p w.wait(IO::READABLE | IO::WRITABLE, 0)
w.write("a")
p r.wait(IO::READABLE, 1)
p r.wait(IO::READABLE | IO::PRIORITY, 0)
p r.read(1)

# IO#wait parks the green thread for IO::READABLE and IO::READABLE | IO::PRIORITY
[IO::READABLE, IO::READABLE | IO::PRIORITY].each do |mask|
  t = Thread.new do
    sleep 0.05
    w.write("x")
  end
  p [mask, r.wait(mask, nil)]
  t.join
  p r.read(1)
end

# IO#wait with IO::PRIORITY alone yields to other green threads before timing out
ran = false
t = Thread.new { ran = true }
p r.wait(IO::PRIORITY, 0.05)
t.join
p ran

# IO#wait with mode symbols
p w.wait(:w) == w
p w.wait(:writable, 0) == w
p w.wait(0, :write) == w
p w.wait(:r, :w, 0) == w
p r.wait(:r, 0)

# Errors
[
  -> { r.timeout = -1 },
  -> { r.timeout = "1" },
  -> { r.timeout = Float::NAN },
  -> { r.timeout = Float::INFINITY },
  -> { r.wait(0, 0) },
  -> { r.wait(0, :bad) },
  -> { r.wait(0, :priority) },
  -> { r.wait(0, 1, :r) },
].each do |f|
  f.call
rescue ArgumentError, TypeError, RangeError => e
  puts "#{e.class}: #{e.message}"
end

r.close
w.close
p (r.timeout = 0.5), r.timeout

# High descriptor (fd >= 1024) mixed-mask waits including IO::PRIORITY
require "fcntl"
soft, hard = Process.getrlimit(:NOFILE)
if hard >= 1040 && soft < 1040
  Process.setrlimit(:NOFILE, 1040, hard)
end
if Process.getrlimit(:NOFILE)[0] >= 1040
  hr, hw = IO.pipe
  hi = IO.for_fd(hr.fcntl(Fcntl::F_DUPFD, 1025), "r")
  p hi_empty: [hi.fileno >= 1024, hi.wait(IO::READABLE, 0), hi.wait(IO::PRIORITY, 0), hi.wait(IO::READABLE | IO::PRIORITY, 0)]
  hw.write("z")
  p hi_data: [hi.wait(IO::READABLE, 0), hi.wait(IO::PRIORITY, 0), hi.wait(IO::READABLE | IO::PRIORITY, 0)]
  hi.read(1)
  t = Thread.new do
    sleep 0.05
    hw.write("q")
  end
  p hi_threaded: hi.wait(IO::READABLE | IO::PRIORITY, nil)
  t.join
  p hi_read: hi.read(1)
  hi.close
  hr.close
  hw.close
end
