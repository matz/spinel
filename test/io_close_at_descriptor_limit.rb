# close works when no descriptor is free: the first close of a program does
# not need one of its own.
Process.setrlimit(Process::RLIMIT_NOFILE, 64, 64)
files = []
begin
  100.times { files << File.open(File::NULL) }
rescue Errno::EMFILE
  puts "limit"
end

first = files.shift
p first.close, first.closed?
begin
  first.read
rescue IOError => e
  puts e.message
end
p first.close

File.open(File::NULL) { |f| p f.read }
r, w = files.pop(2).each(&:close).then { IO.pipe }
w.puts "x"
w.close
p r.read, w.closed?
begin
  w.puts "y"
rescue IOError => e
  puts e.message
end
files.each(&:close)
p files.all?(&:closed?)
