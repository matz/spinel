# A main thread that computes is ended by another thread's kill at its next
# check, its ensure clause and the at_exit hooks run.
at_exit { puts "at_exit" }
m = Thread.main
t = Thread.new { sleep 0.05; m.terminate }
begin
  i = 0
  loop { i += 1 }
ensure
  puts "ensure"
end
