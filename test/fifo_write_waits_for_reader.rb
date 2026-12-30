# File.write and File.binwrite on a FIFO wait for the reader in their own
# thread: the thread that is to read runs meanwhile.
require "tmpdir"

Dir.mktmpdir do |dir|
  path = File.join(dir, "fifo")
  File.mkfifo(path)

  writer = Thread.new { File.write(path, "abc") }
  sleep 0.02
  puts "main runs"
  p File.read(path)
  p writer.value

  writer = Thread.new { File.binwrite(path, "\xE4\x00z") }
  sleep 0.02
  p File.binread(path)
  p writer.value

  reader = Thread.new { File.read(path) }
  sleep 0.02
  p File.write(path, "back")
  p reader.value
end
