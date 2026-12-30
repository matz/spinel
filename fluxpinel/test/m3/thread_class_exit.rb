# Thread.exit ends the calling thread (its ensure runs), and Thread.kill(t)
# ends t; Puma stops its server thread with Thread.exit
t = Thread.new do
  begin
    puts "in"
    Thread.exit
    puts "not here"
  ensure
    puts "ensure"
  end
end
p t.join.equal?(t), t.alive?, t.value
ready = Queue.new
u = Thread.new { ready << true; sleep }
ready.pop
p Thread.kill(u).equal?(u)
u.join
p u.alive?, u.status, u.value
p Thread.respond_to?(:exit), Thread.respond_to?(:kill)
[Fiber.new {}, 1, nil].each do |v|
  begin
    Thread.kill(v)
  rescue TypeError => e
    puts e.message
  end
end
[-> { Thread.exit(1) }, -> { Thread.kill }, -> { Thread.kill(1, 2) }].each do |f|
  f.call
rescue ArgumentError => e
  puts e.message
end
at_exit { puts "at_exit" }
Thread.new { Thread.exit }.join
puts "main goes on"
Thread.exit
puts "not here either"
