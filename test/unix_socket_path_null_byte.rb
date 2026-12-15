# A UNIX socket path with a NUL byte raises ArgumentError, as CRuby's does,
# where the server bound, and the client connected to, the path before it.
require "socket"
require "tmpdir"

dir = File.join(Dir.tmpdir, "sun_nul_#{$$}")
Dir.mkdir(dir)
path = File.join(dir, "s.sock")
def try
  p yield
rescue ArgumentError, SystemCallError => e
  puts "#{e.class}: #{e.message}"
end
try { UNIXServer.new("#{path}\0junk") }
p File.exist?(path)
try { UNIXSocket.new("#{path}\0junk") }
try { UNIXServer.open("#{path}\0junk") }
srv = UNIXServer.new(path)
try { UNIXSocket.open("#{path}\0junk").class }
try { UNIXServer.new("x" * 200 + "\0") }
c = UNIXSocket.new(path)
p c.class
c.close
srv.close
File.delete(path)
Dir.rmdir(dir)
