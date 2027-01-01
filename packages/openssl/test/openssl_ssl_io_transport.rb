# ruby/openssl 4.1 added IO-like transports. Exercise the two retry
# directions and error propagation without opening a socket.
require "openssl"

class Transport
  attr_accessor :mode

  def initialize
    @mode = :retry
  end

  def write_nonblock(bytes, exception: true)
    raise "write keywords" if exception
    case @mode
    when :retry
      :wait_writable
    when :bad
      bytes.bytesize + 1
    when :error
      raise IOError, "write raised"
    else
      bytes.bytesize
    end
  end

  def read_nonblock(size, buf, exception: true)
    raise "read keywords" if exception
    case @mode
    when :bad_read
      "a" * (size + 1)
    when :read_error
      raise IOError, "read raised"
    else
      :wait_readable
    end
  end

  def wait_readable(timeout) = nil
  def wait_writable(timeout) = nil
  def close = nil
  def closed? = false
end

def check_transport
  io = Transport.new
  s = OpenSSL::SSL::SSLSocket.new(io, sync_close: true)
  raise "sync_close" unless s.sync_close
  raise "to_io" unless s.to_io.equal?(io)
  raise "write" unless s.connect_nonblock(exception: false) == :wait_writable
  io.mode = :normal
  raise "read" unless s.connect_nonblock(exception: false) == :wait_readable
  s.close
  [:bad, :bad_read, :error, :read_error].each do |mode|
    obj = Transport.new
    obj.mode = mode
    ssl = OpenSSL::SSL::SSLSocket.new(obj)
    begin
      ssl.connect_nonblock(exception: false)
      raise "missing error"
    rescue TypeError => e
      raise unless mode == :bad || mode == :bad_read
      raise unless e.message.include?("too much data")
    rescue IOError => e
      raise unless mode == :error || mode == :read_error
      raise unless e.message.end_with?("raised")
    ensure
      ssl.close
    end
  end
  io = Transport.new
  s = OpenSSL::SSL::SSLSocket.new(io)
  begin
    s.connect(timeout: 0.001)
    raise "no timeout"
  rescue IO::TimeoutError
  ensure
    s.close
  end
end

if defined?(OpenSSL::NativeTLS)
  check_transport
elsif OpenSSL::SSL::SSLSocket.method_defined?(:ssl_shutdown)
  check_transport
end
puts "ok"
