# Threads that write to one File open for reading too, each with whole records:
# every record is in the file once, wherever the threads' writes fall.
require "tmpdir"

path = File.join(Dir.tmpdir, "file_syswrite_from_threads_#{Process.pid}")

def check(path, mode, name)
  f = File.open(path, mode)
  threads = Array.new(4) do |t|
    Thread.new { 1000.times { |i| yield f, format("%d:%05d\n", t, i) } }
  end
  threads.each(&:join)
  f.close
  lines = File.readlines(path)
  puts "#{name} #{mode}: #{lines.size} records, #{lines.uniq.size} of them different, #{File.size(path)} bytes"
end

check(path, "w+", "syswrite") { |f, s| f.syswrite(s) }
check(path, "w", "syswrite") { |f, s| f.syswrite(s) }
check(path, "w+", "write") { |f, s| f.write(s) }
check(path, "w+", "write and flush") { |f, s| f.write(s); f.flush }
File.delete(path)
