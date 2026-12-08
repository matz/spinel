# The threads alive when main() finishes are killed, so a thread asleep in
# a begin/ensure runs its ensure, after the at_exit hooks, as CRuby's does.
# The exit drain left a blocked thread where it stood and its ensure never
# ran. A thread that only passes is there too, and needs no hook to end.
ready = Queue.new
sleeper = Thread.new do
  begin
    ready << 1
    sleep
  ensure
    puts "sleeper ensure"
  end
end
Thread.new { loop { Thread.pass } }
ready.pop
puts "main done"
