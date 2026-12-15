# A kill of the main thread from another thread ends the program as exit
# does: the ensure clauses of both threads and the at_exit hooks run.
at_exit { puts "at_exit" }
m = Thread.main
q = Queue.new
t = Thread.new do
  begin
    q.pop
    Thread.kill(m)
    puts "killer done"
  ensure
    puts "killer ensure"
  end
end
begin
  puts "before"
  q << 1
  t.join
  puts "after"
ensure
  puts "ensure"
end
puts "end"
