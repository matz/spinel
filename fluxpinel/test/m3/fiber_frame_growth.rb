def deep(n, &b)
  n.zero? ? b.call : deep(n - 1, &b)
end

fibers = [4, 32, 65, 130].map do |n|
  Fiber.new do
    deep(n) do
      Fiber.yield n
      raise "depth #{n}"
    end
  rescue => e
    [e.message, e.backtrace.grep(/in .*deep/).size]
  end
end
p fibers.map(&:resume)
GC.start
p fibers.reverse.map(&:resume)
