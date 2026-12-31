path = "slab-native-#{Process.pid}.tmp"
begin
  File.open(path, "w") do |file|
    ready = Queue.new
    done = Queue.new
    worker = Thread.new do
      ready << true
      done.pop
    end
    ready.pop
    3.times do |round|
      rows = Array.new(3000) { |i| [i, i.to_s] }
      GC.start
      200.times do
        file.flock(File::LOCK_EX)
        file.flock(File::LOCK_UN)
      end
      p rows.last
    end
    done << true
    worker.join
  end
ensure
  File.delete(path) if File.exist?(path)
end
