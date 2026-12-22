# A verify_mode that is no number raises when the context is set up (a fresh context's own mode, which is not
# CRuby's, is packages/openssl/test/openssl_ssl_context_verifies_by_default.rb)
# spinel: int64
require "openssl"
require "socket"

c = OpenSSL::SSL::SSLContext.new
c.set_params
p c.verify_mode, c.verify_hostname

def outcome
  yield
  "ok"
rescue TypeError => e
  "#{e.class}: #{e.message}"
end

tcp = TCPServer.new("127.0.0.1", 0)
io = TCPSocket.new("127.0.0.1", tcp.addr[1])

["0", "none", false, true, :x, nil, 0, 1.0].each do |mode|
  c = OpenSSL::SSL::SSLContext.new
  c.verify_mode = mode
  p c.verify_mode
  puts outcome { c.setup }, c.frozen?

  c = OpenSSL::SSL::SSLContext.new
  c.set_params(verify_mode: mode)
  p c.verify_mode
  puts outcome { OpenSSL::SSL::SSLSocket.new(io, c) }

  server = OpenSSL::SSL::SSLContext.new
  server.verify_mode = mode
  puts outcome { OpenSSL::SSL::SSLSocket.new(io, server) }
end

# a mode outside a C int raises RangeError when the context is set up
[2**32, 2**32 + 1, 2**31, -2**31 - 1, 2**64, 1e30, Float::NAN, Float::INFINITY, 2**31 - 1, -1, -2**31, 1.9].each do |mode|
  c = OpenSSL::SSL::SSLContext.new
  c.verify_mode = mode
  begin
    c.setup
    puts "ok"
  rescue RangeError => e
    puts "#{e.class}: #{e.message}"
  end
end

# SSLServer#accept closes the accepted socket when its context cannot make an SSLSocket: its one client reads EOF
["none", 2**32].each do |mode|
  ctx = OpenSSL::SSL::SSLContext.new
  ctx.verify_mode = mode
  listener = TCPServer.new("127.0.0.1", 0)
  server = OpenSSL::SSL::SSLServer.new(listener, ctx)
  client = TCPSocket.new("127.0.0.1", listener.addr[1])
  begin
    server.accept
  rescue TypeError, RangeError => e
    puts e.class
  end
  p IO.select([client], nil, nil, 5) ? client.read(1) : :open
  client.close
  listener.close
end

# an omitted context is a fresh one; an explicit nil, or a value that is no context, is a TypeError
p OpenSSL::SSL::SSLSocket.new(io).context.class
[nil, 1, "x"].each do |context|
  OpenSSL::SSL::SSLSocket.new(io, context)
  puts "ok"
rescue TypeError => e
  puts e.message
end

# a verify_mode object answers to_int; one with to_i or to_str alone does not
class Mode
  def initialize(value) = @value = value
  def to_int = @value
end

class Loose
  def to_i = 1
  def to_str = "1"
end

[Mode.new(1), Mode.new(2**32), Loose.new].each do |mode|
  c = OpenSSL::SSL::SSLContext.new
  c.verify_mode = mode
  c.setup
  puts "ok"
rescue TypeError, RangeError => e
  puts "#{e.class}: #{e.message}"
end

# to_int is asked once, at setup, and must give an Integer
class Once
  def initialize = @asked = 0
  def to_int = (@asked += 1) == 1 ? 1 : 0
  attr_reader :asked
end

class Wordy
  def to_int = "1"
end

once = Once.new
c = OpenSSL::SSL::SSLContext.new
c.verify_mode = once
OpenSSL::SSL::SSLSocket.new(io, c)
p once.asked, c.frozen?
begin
  c = OpenSSL::SSL::SSLContext.new
  c.verify_mode = Wordy.new
  c.setup
rescue TypeError => e
  puts e.message
end

# a context cannot be copied
class CopyContext < OpenSSL::SSL::SSLContext; end

[OpenSSL::SSL::SSLContext.new, CopyContext.new].each do |context|
  context.setup
  [-> { context.dup }, -> { context.clone }, -> { context.clone(freeze: false) }].each do |copy|
    copy.call
    puts "copied"
  rescue NoMethodError => e
    puts e.message
  end
end

# freeze sets the context up: to_int is asked once, and a value that is no mode raises before it freezes
once = Once.new
c = OpenSSL::SSL::SSLContext.new
c.verify_mode = once
c.freeze
2.times { OpenSSL::SSL::SSLSocket.new(io, c) }
p once.asked, c.frozen?, c.setup
c = OpenSSL::SSL::SSLContext.new
c.verify_mode = "x"
begin
  c.freeze
rescue TypeError => e
  puts e.message
end
p c.frozen?
c.verify_mode = 0
p c.setup, c.setup
