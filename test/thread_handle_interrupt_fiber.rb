# A Fiber the thread resumes inside Thread.handle_interrupt runs under the
# mask, one made before the mask too, and a mask the Fiber enters overrides it

begin
  Thread.handle_interrupt(Exception => :never) do
    Fiber.new do
      Thread.current.raise(RuntimeError, "held")
      puts "inside"
    end.resume
    puts "resumed"
  end
rescue => e
  puts "rescued #{e.message}"
end
# a Fiber made before the mask
f = Fiber.new do
  Thread.current.raise(RuntimeError, "held2")
  puts "inside2"
end
begin
  Thread.handle_interrupt(Exception => :never) do
    f.resume
    puts "resumed2"
  end
rescue => e
  puts "rescued #{e.message}"
end
# an inner mask in the Fiber overrides
begin
  Thread.handle_interrupt(Exception => :never) do
    Fiber.new do
      Thread.handle_interrupt(Exception => :immediate) do
        Thread.current.raise(RuntimeError, "now")
        puts "not here"
      end
    rescue => e
      puts "fiber rescued #{e.message}"
    end.resume
    puts "resumed3"
  end
rescue => e
  puts "rescued #{e.message}"
end

# A mask a Fiber enters stays in force on the thread after the Fiber
# yields, until its block ends
f = Fiber.new do
  Thread.handle_interrupt(RuntimeError => :never) do
    Fiber.yield
    puts "fiber resumed under its mask"
  end
rescue => e
  puts "fiber: #{e.message}"
end
f.resume
begin
  Thread.current.raise(RuntimeError, "held past the yield")
  sleep 0.01
  puts "main waited with the raise held"
  f.resume
rescue => e
  puts "main: #{e.message}"
end
