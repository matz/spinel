require_relative "waitfd"
reader, writer = IO.pipe
r = reader.fileno
w = writer.fileno
p WaitFd.wait_for(r, WaitFd::READ, 0)
p WaitFd.wait_for(r, WaitFd::READ, 1)
p WaitFd.wait_for(w, WaitFd::WRITE, 1) == WaitFd::WRITE
writer.write("x")
writer.flush
p WaitFd.wait_for(r, WaitFd::READ, 1000) == WaitFd::READ
p WaitFd.wait_for(r, WaitFd::READ, nil) == WaitFd::READ
p WaitFd.wait_for(r, WaitFd::PRIORITY, 10)
p WaitFd.wait_for(r, WaitFd::READ | WaitFd::PRIORITY, 10) == WaitFd::READ
p WaitFd.plain(r, w) == [WaitFd::READ, WaitFd::WRITE]
reader.read(1)
writer.close
p WaitFd.wait_for(r, WaitFd::READ, 1000) == WaitFd::READ
reader.close
begin
  WaitFd.wait_for(r, WaitFd::READ, 1)
rescue SystemCallError => e
  p e.class
end
# a pipe whose reader has closed
reader, writer = IO.pipe
reader.close
p WaitFd.wait_for(writer.fileno, WaitFd::WRITE, 1000) & WaitFd::WRITE == WaitFd::WRITE
p WaitFd.wait_for(writer.fileno, WaitFd::READ | WaitFd::WRITE, 1000) & WaitFd::WRITE == WaitFd::WRITE
# a signal ends a priority wait
reader, writer = IO.pipe
pid = spawn("sleep 0.3; kill -INT #{Process.pid}")
begin
  p WaitFd.wait_for(reader.fileno, WaitFd::PRIORITY, 5000)
rescue Interrupt => e
  p e.class
end
Process.wait(pid)
p WaitFd.wait_for(reader.fileno, WaitFd::PRIORITY, 1)
