# An `exit` from main ends the program as main's end does: the at_exit hooks
# run, then the threads still alive are killed and their ensure clauses run,
# as CRuby's are. The exit took the process down without the kill, so the
# ensure of a thread asleep, or of one that only yields, never ran. The
# thread here sleeps, so its ensure is the one output after the hook.
ready = Queue.new
Thread.new do
  begin
    ready << 1
    sleep
  ensure
    puts "sleeper ensure"
  end
end
Thread.new { loop { Thread.pass } }
ready.pop
at_exit { puts "at_exit" }
puts "main done"
exit 3
