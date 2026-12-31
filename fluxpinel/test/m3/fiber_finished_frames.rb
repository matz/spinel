def make_return
  Fiber.new { proc { return 1 } }.resume
end

saved = make_return
readers = 40.times.map { |i| Fiber.new { proc { i * 2 } }.resume }
failures = 10.times.map do |i|
  begin
    Fiber.new { raise "failed #{i}" }.resume
  rescue => e
    e
  end
end
GC.start
p readers.map(&:call).sum
p failures.map(&:message)
p failures.first.backtrace.first.include?("fiber_finished_frames.rb")
begin
  saved.call
rescue LocalJumpError => e
  p e.class
end
p Thread.new { Fiber.new { 42 }.resume }.value
