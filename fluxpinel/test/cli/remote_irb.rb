# remote_irb.rb -- a client of --irb-port in the same process: the main
# program connects to the listener, types as a telnet client would, and
# prints the answers of IRB. With a Reline that cannot run on a socket the
# listener is not there, and the program prints "skip".
require "socket"

port = Fluxpinel::RemoteIRB.port
if port.nil?
  puts "skip"
  exit
end

s = TCPSocket.new("127.0.0.1", port)
seen = "".b   # the telnet negotiation has bytes that are not UTF-8
deadline = Time.now + 10
# the screen as ASCII: without the bytes of the telnet negotiation and the
# escape sequences (colors, cursor moves)
plain = -> { seen.bytes.select { |b| b < 128 }.pack("C*").gsub(/\e\[[0-9;?]*[A-Za-z]/, "") }

# Reads until the screen holds text, and answers the cursor position query
# of Reline as a terminal does.
wait_for = lambda do |text|
  until plain.call.include?(text)
    raise "timeout: #{text.inspect} not in #{seen.inspect}" if Time.now > deadline
    next unless s.wait_readable(0.1)
    chunk = s.readpartial(4096)
    seen << chunk
    s.write("\e[1;1R") if chunk.include?("\e[6n")
  end
end

wait_for.call("irb(main):001")
s.write("1 + 1\r")
wait_for.call("=> 2\r\n")
s.write("'ab' + 'c'\r")
wait_for.call("=> \"abc\"\r\n")
# Ctrl-C stops an evaluation, and drops the line at the prompt
# (the evaluation prints "start": Ctrl-C before it does nothing)
s.write("puts 'st' + 'art'; sleep 30\r")
wait_for.call("\r\nstart\r\n")
s.write("\x03")
wait_for.call("abort then interrupt!")
wait_for.call("irb(main):004")
s.write("1 +")
wait_for.call("1 +")
s.write("\x03")
wait_for.call("^C\r\n")
# a definition of three lines: the prompt waits for the end
s.write("def twice(x)\r")
wait_for.call("irb(main):005* ")
s.write("  x * 2\r")
wait_for.call("irb(main):006* ")
s.write("end\r")
wait_for.call("=> :twice\r\n")
s.write("twice(21)\r")
wait_for.call("=> 42\r\n")
# a call that Fluxpinel does not have raises, and the session goes on
s.write("[1].member?(1) { 2 }\r")
wait_for.call("unsupported block for the builtin Array#member? (NotImplementedError)")
wait_for.call("irb(main):009")
s.write("twice(4)\r")
wait_for.call("=> 8\r\n")
# Tab opens the completion dialog with the methods of the receiver
s.write("[1, 2].ma\t")
wait_for.call("map!")
wait_for.call("max_by")
s.write("\x03")
wait_for.call("max_by\n^C\r\n")
s.write("exit\r")
begin
  s.read
rescue SystemCallError
  # the server closed first
end
puts plain.call.scan(/=> .*?\r\n/).map(&:chomp)
puts plain.call.scan(/abort then interrupt!|\^C\r\n/).map(&:chomp).uniq
puts "bye"

# A client that closes the connection with no exit ends its session with no
# message of the listener, and the next client gets a session.
require "stringio"
log = $stderr = StringIO.new
s = TCPSocket.new("127.0.0.1", port)
seen = "".b
deadline = Time.now + 10
s.write("1 + 1\r")
wait_for.call("=> 2\r\n")
s.close
seen = "".b
deadline = Time.now + 10
# the listener says "busy" until the session of the closed connection ends
loop do
  s = TCPSocket.new("127.0.0.1", port)
  s.wait_readable(5)
  seen = s.readpartial(4096)
  break unless seen.start_with?("busy")
  raise "timeout: the listener stays busy" if Time.now > deadline
  s.close
  sleep 0.1
end
s.write("2 + 3\r")
wait_for.call("=> 5\r\n")
s.write("exit\r")
begin
  s.read
rescue SystemCallError
  # the server closed first
end
$stderr = STDERR
puts "closed: #{log.string.inspect}"
