# The runtime opens descriptors of its own as threads wait on I/O, and none takes a number the program has closed:
# IO.for_fd of such a number raises Errno::EBADF.
require "socket"
def answering(numbers)
  numbers.select do |n|
    IO.for_fd(n, autoclose: false)
    true
  rescue Errno::EBADF, ArgumentError
    false
  end
end
# (what the program was started with: a CI runner may hand down descriptors of its own)
inherited = answering(100..140)
files = 3.times.map { File.open(File::NULL) }
pipes = 8.times.map { IO.pipe }
numbers = (files + pipes.flatten).map(&:fileno)
files.each(&:close)
# (a lookup runs on a thread of the runtime, which answers through a pipe)
address = Addrinfo.tcp("127.0.0.1", 80)
p Thread.new { address.getnameinfo(Socket::NI_NUMERICHOST | Socket::NI_NUMERICSERV) }.value
threads = pipes.map do |r, _|
  Thread.new do
    n = 0
    300_000.times { n += 1 }
    r.read(1)
  end
end
sleep 0.2
pipes.each { |_, w| w << "x" }
p threads.map(&:value).tally
pipes.flatten.each(&:close)

answers = numbers.map do |n|
  IO.for_fd(n, autoclose: false)
  :open
rescue Errno::EBADF
  :closed
rescue ArgumentError
  :reserved
end
p answers.tally

# nor does the lookup's pipe, kept for the next one, answer as the program's
p (answering(100..140) - inherited).size
