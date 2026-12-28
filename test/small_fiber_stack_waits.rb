# On a small fiber stack a call that asks for the room of its wait must not ask
# for the whole stack. The program runs itself again with a stack of 24 KB for
# each thread, and one of 64 KB for the calls whose own frames are large: built
# without optimization, IO.popen and its close need 46 KB.
require "rbconfig"
require "socket"

def try
  Thread.new do
    yield
    :ok
  rescue SystemStackError
    :raised
  end.value
end

case ENV["SPINEL_FIBER_STACK"]
when "24k"
  server = TCPServer.new("127.0.0.1", 0)
  port = server.addr[1]
  p backtick: try { `true` }
  p system: try { system("true") }
  p spawn: try { Process.wait(spawn("true")) }
  p thread: try { Thread.new { 1 }.value }
  p trap: try { trap("USR2") { 1 } }
  p connect: try { TCPSocket.new("127.0.0.1", port).close }
  p accept: try { server.accept.close }
  p sleep: try { sleep 0.0001 }
when "64k"
  p popen: try { IO.popen("true").close }
  p lookup: try { Addrinfo.getaddrinfo("localhost", 80) }
else
  again = $0.end_with?(".rb") ? [RbConfig.ruby, $0] : [$0]
  %w[24k 64k].each do |size|
    IO.popen({ "SPINEL_FIBER_STACK" => size }, again) { |io| puts io.read }
  end
end
