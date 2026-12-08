# An `exit` with no at_exit hook and no handler ends the program at once,
# by a path of its own: the threads still alive are killed there too, and
# the ensure of the thread that only yields runs before the process ends.
ready = Queue.new
Thread.new do
  begin
    ready << 1
    loop { Thread.pass }
  ensure
    puts "passer ensure"
  end
end
ready.pop
puts "main done"
exit 0
