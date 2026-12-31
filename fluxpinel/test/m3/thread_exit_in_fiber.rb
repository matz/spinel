# a thread that ends itself inside a Fiber ends, with the ensures of each
# fiber on the way; a Fiber that kills itself ends alone
log = []
t = Thread.new do
  begin
    Fiber.new do
      begin
        Fiber.new do
          begin
            Thread.current.kill
          ensure
            log << :inner
          end
        end.resume
        log << :NOT_outer
      ensure
        log << :outer
      end
    end.resume
    log << :NOT_thread
  ensure
    log << :thread
  end
end
t.join
p log, t.status, t.value
# a Fiber killing itself ends only the Fiber
f = Fiber.new { Fiber.current.kill; :not }
p f.resume, f.alive?
t = Thread.new { g = Fiber.new { Fiber.current.kill }; g.resume; :after }
p t.value
# an Enumerator's fiber inside a thread
t = Thread.new do
  e = Enumerator.new { |y| y << 1; Thread.current.kill; y << 2 }
  p e.next
  e.next
  log << :NOT4
end
t.join
p log.include?(:NOT4), t.status
# kill from outside while the thread is inside a fiber
q = Queue.new
t = Thread.new { Fiber.new { q << 1; sleep }.resume; log << :NOT5 }
q.pop
t.kill
t.join
p log.include?(:NOT5), t.status
# at the top of the main thread a Fiber may exit the program's thread
at_exit { puts "at_exit" }
Fiber.new { Thread.current.kill }.resume
puts "NOT main"
