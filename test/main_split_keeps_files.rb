# A top level past 64 KB of C compiles to parts. A file that only a local of
# the first part holds stays open to the end of the program: the collector
# closes the read end of a pipe nothing holds, and a write then raises EPIPE.
class Keep
  def initialize(io) = @io = io
  def fd? = @io.fileno > 2
end

class Edge
  include Comparable
  attr_reader :n
  def initialize(n, io)
    @n = n
    @io = io
  end
  def <=>(o) = n <=> o.n
end

def fiber_of(io) = Fiber.new { Fiber.yield 1; io.fileno }
def thread_of(io) = Thread.new { io }

def boom(n) = raise(ArgumentError, "bad #{n}")

plain, to_plain = IO.pipe
kept, to_kept = IO.pipe
held = Keep.new(kept)
kept = nil
listed, to_listed = IO.pipe
list = [listed, 1]
listed = nil
boxed, to_boxed = IO.pipe
either = ARGV.empty? ? boxed : 5
boxed = nil
p plain.closed?, held.fd?, list.size, either.nil?
in_fiber, to_fiber = IO.pipe
fiber = fiber_of(in_fiber)
fiber.resume
in_fiber = nil
in_thread, to_thread = IO.pipe
thread = thread_of(in_thread)
thread.join
in_thread = nil
in_queue, to_queue = IO.pipe
queue = Queue.new
queue << in_queue
in_queue = nil
in_method, to_method = IO.pipe
meth = in_method.method(:fileno)
in_method = nil
in_range, to_range = IO.pipe
range = (Edge.new(1, in_range)..Edge.new(2, nil))
in_range = nil
in_error, to_error = IO.pipe
error = StandardError.new("m")
error.instance_variable_set(:@io, in_error)
in_error = nil
in_string, to_string = IO.pipe
string = "s" * (ARGV.size + 3)
string.instance_variable_set(:@io, in_string)
in_string = nil
in_under, to_under = IO.pipe
__keep = in_under
in_under = nil
seen = []
begin; boom(1); rescue => e; seen << [e.message, "1" * 2, e.message.size + 1]; end
begin; boom(2); rescue => e; seen << [e.message, "2" * 2, e.message.size + 2]; end
begin; boom(3); rescue => e; seen << [e.message, "3" * 2, e.message.size + 3]; end
begin; boom(4); rescue => e; seen << [e.message, "4" * 2, e.message.size + 4]; end
begin; boom(5); rescue => e; seen << [e.message, "5" * 2, e.message.size + 5]; end
begin; boom(6); rescue => e; seen << [e.message, "6" * 2, e.message.size + 6]; end
begin; boom(7); rescue => e; seen << [e.message, "7" * 2, e.message.size + 7]; end
begin; boom(8); rescue => e; seen << [e.message, "8" * 2, e.message.size + 8]; end
begin; boom(9); rescue => e; seen << [e.message, "9" * 2, e.message.size + 9]; end
begin; boom(10); rescue => e; seen << [e.message, "10" * 2, e.message.size + 10]; end
begin; boom(11); rescue => e; seen << [e.message, "11" * 2, e.message.size + 11]; end
begin; boom(12); rescue => e; seen << [e.message, "12" * 2, e.message.size + 12]; end
begin; boom(13); rescue => e; seen << [e.message, "13" * 2, e.message.size + 13]; end
begin; boom(14); rescue => e; seen << [e.message, "14" * 2, e.message.size + 14]; end
begin; boom(15); rescue => e; seen << [e.message, "15" * 2, e.message.size + 15]; end
begin; boom(16); rescue => e; seen << [e.message, "16" * 2, e.message.size + 16]; end
begin; boom(17); rescue => e; seen << [e.message, "17" * 2, e.message.size + 17]; end
begin; boom(18); rescue => e; seen << [e.message, "18" * 2, e.message.size + 18]; end
begin; boom(19); rescue => e; seen << [e.message, "19" * 2, e.message.size + 19]; end
begin; boom(20); rescue => e; seen << [e.message, "20" * 2, e.message.size + 20]; end
begin; boom(21); rescue => e; seen << [e.message, "21" * 2, e.message.size + 21]; end
begin; boom(22); rescue => e; seen << [e.message, "22" * 2, e.message.size + 22]; end
begin; boom(23); rescue => e; seen << [e.message, "23" * 2, e.message.size + 23]; end
begin; boom(24); rescue => e; seen << [e.message, "24" * 2, e.message.size + 24]; end
begin; boom(25); rescue => e; seen << [e.message, "25" * 2, e.message.size + 25]; end
begin; boom(26); rescue => e; seen << [e.message, "26" * 2, e.message.size + 26]; end
begin; boom(27); rescue => e; seen << [e.message, "27" * 2, e.message.size + 27]; end
begin; boom(28); rescue => e; seen << [e.message, "28" * 2, e.message.size + 28]; end
begin; boom(29); rescue => e; seen << [e.message, "29" * 2, e.message.size + 29]; end
begin; boom(30); rescue => e; seen << [e.message, "30" * 2, e.message.size + 30]; end
begin; boom(31); rescue => e; seen << [e.message, "31" * 2, e.message.size + 31]; end
begin; boom(32); rescue => e; seen << [e.message, "32" * 2, e.message.size + 32]; end
begin; boom(33); rescue => e; seen << [e.message, "33" * 2, e.message.size + 33]; end
begin; boom(34); rescue => e; seen << [e.message, "34" * 2, e.message.size + 34]; end
begin; boom(35); rescue => e; seen << [e.message, "35" * 2, e.message.size + 35]; end
begin; boom(36); rescue => e; seen << [e.message, "36" * 2, e.message.size + 36]; end
begin; boom(37); rescue => e; seen << [e.message, "37" * 2, e.message.size + 37]; end
begin; boom(38); rescue => e; seen << [e.message, "38" * 2, e.message.size + 38]; end
begin; boom(39); rescue => e; seen << [e.message, "39" * 2, e.message.size + 39]; end
begin; boom(40); rescue => e; seen << [e.message, "40" * 2, e.message.size + 40]; end
begin; boom(41); rescue => e; seen << [e.message, "41" * 2, e.message.size + 41]; end
begin; boom(42); rescue => e; seen << [e.message, "42" * 2, e.message.size + 42]; end
begin; boom(43); rescue => e; seen << [e.message, "43" * 2, e.message.size + 43]; end
begin; boom(44); rescue => e; seen << [e.message, "44" * 2, e.message.size + 44]; end
begin; boom(45); rescue => e; seen << [e.message, "45" * 2, e.message.size + 45]; end
begin; boom(46); rescue => e; seen << [e.message, "46" * 2, e.message.size + 46]; end
begin; boom(47); rescue => e; seen << [e.message, "47" * 2, e.message.size + 47]; end
begin; boom(48); rescue => e; seen << [e.message, "48" * 2, e.message.size + 48]; end
begin; boom(49); rescue => e; seen << [e.message, "49" * 2, e.message.size + 49]; end
begin; boom(50); rescue => e; seen << [e.message, "50" * 2, e.message.size + 50]; end
begin; boom(51); rescue => e; seen << [e.message, "51" * 2, e.message.size + 51]; end
begin; boom(52); rescue => e; seen << [e.message, "52" * 2, e.message.size + 52]; end
begin; boom(53); rescue => e; seen << [e.message, "53" * 2, e.message.size + 53]; end
begin; boom(54); rescue => e; seen << [e.message, "54" * 2, e.message.size + 54]; end
begin; boom(55); rescue => e; seen << [e.message, "55" * 2, e.message.size + 55]; end
begin; boom(56); rescue => e; seen << [e.message, "56" * 2, e.message.size + 56]; end
begin; boom(57); rescue => e; seen << [e.message, "57" * 2, e.message.size + 57]; end
begin; boom(58); rescue => e; seen << [e.message, "58" * 2, e.message.size + 58]; end
begin; boom(59); rescue => e; seen << [e.message, "59" * 2, e.message.size + 59]; end
begin; boom(60); rescue => e; seen << [e.message, "60" * 2, e.message.size + 60]; end
GC.start
GC.start
[to_plain, to_kept, to_listed, to_boxed, to_fiber, to_thread, to_queue, to_method, to_range, to_error, to_string, to_under].each do |w|
  w.write("x")
  w.flush
  puts "open"
rescue Errno::EPIPE
  puts "the read end is closed"
end
p seen.size, seen.last
