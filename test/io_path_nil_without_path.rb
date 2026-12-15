# IO#path and #to_path are nil for a stream with no path (a TCP or UDP
# socket, a pipe, IO.new on a descriptor), as CRuby answers; a File's, a
# standard stream's and a UNIX client socket's stay as they were
require "socket"
t = TCPServer.new("127.0.0.1", 0)
p t.path
r, w = IO.pipe
p r.path
p STDIN.path, STDOUT.path
f = File.open("/etc/hosts")
p f.path
out = IO.new(1, autoclose: false)
p out.path
u = UDPSocket.new
p u.path
p t.to_path
p r.to_path
x = [t, f][ARGV.size]
p x.path
pth = "iopath_#{Process.pid}.sock"
us = UNIXServer.new(pth)
uc = UNIXSocket.new(pth)
p uc.path
us.close; uc.close
File.delete(pth)
