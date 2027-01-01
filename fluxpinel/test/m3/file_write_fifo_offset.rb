# File.write at an offset opens a FIFO while the other threads run, the one
# that is to read it among them
require "tmpdir"
Dir.mktmpdir do |dir|
  fifo = File.join(dir, "fifo")
  File.mkfifo(fifo)
  [{}, { encoding: "UTF-8" }].each do |opts|
    reader = Thread.new do
      sleep 0.1
      File.open(fifo, File::RDONLY | File::NONBLOCK) { sleep 0.3 }
      :read
    end
    begin
      File.write(fifo, "x", 0, **opts)
    rescue Errno::ESPIPE
      p :espipe
    end
    p reader.value
  end
end
