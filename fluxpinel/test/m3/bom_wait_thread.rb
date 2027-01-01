# IO#set_encoding_by_bom on an empty pipe lets the thread that writes the mark run.
reader, writer = IO.pipe
reader.binmode
waiting = Queue.new
thread = Thread.new do
  waiting << true
  reader.set_encoding_by_bom
end
waiting.pop
sleep 0.05
writer.write("\xef\xbb\xbfabc")
writer.close
p thread.value, reader.read
reader.close
