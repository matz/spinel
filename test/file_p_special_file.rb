# File.file? is true for a regular file alone: a named pipe or a device is
# neither a directory nor a file. A program that read what it accepted waited
# for the pipe's writer.
require "tmpdir"
base = Dir.tmpdir + "/spinel_file_p_#{Process.pid}"
File.mkfifo(base + ".fifo")
File.write(base + ".txt", "x")
File.symlink(base + ".fifo", base + ".link")
[".fifo", ".txt", ".link", ".none"].each do |ext|
  path = base + ext
  puts "#{ext} #{File.file?(path)} #{FileTest.file?(path)} #{File.exist?(path)}"
end
p File.file?("/dev/null"), File.file?(Dir.tmpdir), File.file?("/")
p File.stat(base + ".fifo").file?
p [".fifo", ".txt"].map { |e| base + e }.select { |f| File.file?(f) }.size
begin
  File.file?(nil)
rescue TypeError => e
  puts e.message
end
[".fifo", ".txt", ".link"].each { |ext| File.delete(base + ext) }
