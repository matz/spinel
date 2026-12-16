# SIGINT and SIGTERM with no trap, in a program that starts threads: the
# Interrupt (SignalException "SIGTERM") is raised in the main thread, in a
# sleep, a loop, a join and a Queue#pop, so its rescue and ensure run, and
# trap reads the signal as "DEFAULT" and puts that default back.
$stdout.sync = true
def run(sig)
  th = Thread.new { sleep 0.2; Process.kill(sig, Process.pid); sleep 5; puts "thread not stopped" }
  begin
    sleep 3
    puts "not interrupted"
  rescue Interrupt => e
    puts "Interrupt #{e.class} #{e.message.inspect} #{e.signo}"
  rescue SignalException => e
    puts "SignalException #{e.class} #{e.message.inspect} #{e.signo}"
  ensure
    puts "ensure #{sig}"
  end
  th.kill
end
run("INT")
run("TERM")
# busy loop in main
th = Thread.new { sleep 0.2; Process.kill("INT", Process.pid) }
begin
  i = 0
  t0 = Time.now
  while Time.now - t0 < 3
    i += 1
  end
  puts "loop not interrupted"
rescue Interrupt
  puts "loop interrupted"
end
th.join
# main joins a thread
th = Thread.new { sleep 0.2; Process.kill("INT", Process.pid); sleep 3 }
begin
  th.join
  puts "join not interrupted"
rescue Interrupt
  puts "join interrupted"
end
p trap("INT", "DEFAULT")
th = Thread.new { sleep 0.2; Process.kill("INT", Process.pid); sleep 3 }
begin
  th.join
rescue Interrupt
  puts "again interrupted"
end
q = Queue.new
th = Thread.new { sleep 0.2; Process.kill("TERM", Process.pid); sleep 3 }
begin
  q.pop
rescue SignalException => e
  puts "pop #{e.message}"
end
