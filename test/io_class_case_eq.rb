# `File === io`, `TCPSocket === s`: which class a handle is of is told at run
# time, as #is_a? and `case`/`when` tell it.
require "socket"

server = TCPServer.new("127.0.0.1", 0)
client = TCPSocket.new("127.0.0.1", server.addr[1])
socket = Socket.new(:INET, :STREAM)
udp = UDPSocket.new
one, two = UNIXSocket.pair
file = File.open(__FILE__)
reader, writer = IO.pipe

p [IO === server, BasicSocket === server, IPSocket === server, TCPSocket === server, TCPServer === server]
p [File === server, UDPSocket === server, UNIXSocket === server, Socket === server]
p [IO === client, BasicSocket === client, IPSocket === client, TCPSocket === client]
p [File === client, TCPServer === client, Socket === client]
p [BasicSocket === socket, Socket === socket, IPSocket === socket, TCPSocket === socket]
p [IPSocket === udp, UDPSocket === udp, TCPSocket === udp]
p [UNIXSocket === one, UNIXServer === one, IPSocket === one]
p [IO === file, File === file, BasicSocket === file, Socket === file]
p [IO === reader, File === reader, IO === $stdout, File === $stdout]
p [Object === file, BasicObject === file, Kernel === file, Enumerable === file, Comparable === file]
p [NilClass === file, String === file, Integer === file, Array === file, TrueClass === file]

# the same answer as a condition, and with the operand run once
puts "a file" if File === file
puts "a socket" unless File === client
opened = 0
p File === (opened += 1; file), Socket === (opened += 1; file), opened

def with(io)
  return "no block" unless block_given? && Socket === io
  yield io
end
p with(socket) { |s| s.class }, with(file) { |s| s.class }

def path_of(io) = File === io ? File.basename(io.path) : io.class.name
p path_of(file), path_of(one), path_of(reader)

# a handle that is nil, and a File::Stat
none = IO.select([reader], nil, nil, 0)&.first&.first
p [IO === none, File === none, NilClass === none, Object === none]
late = nil
late = File.open(__FILE__) if ARGV.size > 5
p [IO === late, File === late, NilClass === late, Object === late]
stat = File.stat(__FILE__)
p [File::Stat === stat, IO === stat, File === stat, Comparable === stat, Enumerable === stat, Object === stat]

# a class of the program's, and a module mixed into IO
module Loud; end
class IO
  include Loud
end
class Other; end
p [Loud === file, Loud === client, Other === file]
p [File === file, IO === client]

[server, client, socket, udp, one, two, file, reader, writer].each(&:close)
p [File === file, TCPSocket === client]
