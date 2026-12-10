# A #reopen onto a file, while another thread waits in accept on the same
# server, goes through; the accept then fails on what the descriptor holds,
# or on the close after it.
# An accept that lost a pending connection to another acceptor waits for
# the next one holding its use of the handle, and the reopen waited for
# that use: both threads hung.
require "socket"
require "tmpdir"
path = File.join(Dir.tmpdir, "spinel_reopen_while_accepting_#{Process.pid}")
s = TCPServer.new("127.0.0.1", 0)
port = s.addr[1]
ts = 2.times.map do
  Thread.new do
    s.accept.close
    :accepted
  rescue SystemCallError, IOError => e
    e.is_a?(SystemCallError) || e.is_a?(IOError)
  end
end
sleep 0.3
TCPSocket.new("127.0.0.1", port).close
sleep 0.3
s.reopen(path, "w")
puts "reopened"
s.close
p ts.map { |t| t.join(5)&.value }.sort_by(&:to_s)
File.delete(path)
