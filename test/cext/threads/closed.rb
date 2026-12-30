require_relative 'cxl_sample'
# a descriptor closed under an untimed wait, with and without IO#close
[:close, :close_fd].each do |how|
  reader, _writer = IO.pipe
  fd = reader.fileno
  waiter = Thread.new { CxlSample.wait_closed(fd) }
  sleep 0.1
  how == :close ? reader.close : CxlSample.close_fd(fd)
  raise "#{how} left the wait parked" unless waiter.join(10)
  puts "#{how} #{waiter.value}"
  $stdout.flush
end
exit!(0)
