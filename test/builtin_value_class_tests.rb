# is_a?, instance_of?, Class#=== and `case`/`when` of the builtin values whose
# class the compiler knows from their type: a Dir, a Process::Status, a
# Process::Tms, a curried Proc, ARGF, an Addrinfo and a Socket::Option.
require "socket"

dir = Dir.open("/tmp")
p [dir.is_a?(Dir), dir.is_a?(Enumerable), dir.kind_of?(Object), dir.is_a?(IO), dir.instance_of?(Dir), dir.instance_of?(Object)]
p [Dir === dir, Enumerable === dir, IO === dir, String === dir, NilClass === dir]

system("true")
status = $?
p [status.is_a?(Process::Status), status.is_a?(Object), status.is_a?(Enumerable), status.instance_of?(Process::Status)]
p [Process::Status === status, Integer === status]

times = Process.times
p [times.is_a?(Process::Tms), times.is_a?(Struct), times.is_a?(Enumerable), times.is_a?(Array), times.instance_of?(Struct)]
p [Process::Tms === times, Struct === times, Enumerable === times, Comparable === times]

add = ->(a, b) { a + b }.curry
p [add.is_a?(Proc), add.instance_of?(Proc), add.is_a?(Method), Proc === add, String === add]

p [ARGF.is_a?(Enumerable), ARGF.is_a?(Object), ARGF.is_a?(IO), IO === ARGF, Enumerable === ARGF]

address = Addrinfo.tcp("127.0.0.1", 1)
p [address.is_a?(Addrinfo), address.is_a?(Object), address.is_a?(String), String === address, Object === address]
socket = Socket.new(:INET, :STREAM)
option = socket.getsockopt(:SOCKET, :REUSEADDR)
p [option.is_a?(Socket::Option), option.is_a?(Object), String === option]

# as a condition, and with the operand run once
puts "a dir" if Dir === dir
puts "no io" unless dir.is_a?(IO)
case dir when IO then puts "io" when Enumerable then puts "enumerable" end
case times when Struct then puts "struct" else puts "else" end
runs = 0
p Dir === (runs += 1; dir), (runs += 1; dir).is_a?(String), runs

# a slot that can be nil
def open_dir(path) = File.directory?(path) ? Dir.open(path) : nil
none = open_dir("/no such dir")
p [none.is_a?(Dir), Dir === none, NilClass === none, none.is_a?(NilClass), none.is_a?(Object)]
some = open_dir("/tmp")
p [some.is_a?(Dir), Dir === some, NilClass === some, none.nil?]

# the same values boxed
[dir, status, times, add, ARGF, address, option, 1, nil].each do |v|
  p [v.is_a?(Dir), v.is_a?(Process::Status), v.is_a?(Process::Tms), v.is_a?(Struct), v.is_a?(Proc), v.is_a?(Enumerable), v.is_a?(Object), v.is_a?(IO)]
  p [Dir === v, Process::Status === v, Process::Tms === v, Struct === v, Proc === v, Enumerable === v, Object === v, IO === v]
end

# a module the program mixes in
module Tagged; end
class Dir
  include Tagged
end
p [dir.is_a?(Tagged), Tagged === dir, status.is_a?(Tagged), Dir === dir]
[dir, some, socket].each(&:close)
