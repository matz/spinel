# a fork from a Fiber of a thread: the thread is the main thread of the child, inside that Fiber
Thread.current[:x] = :root
$stdout.sync = true
def show = p([Thread.current[:x], Thread.main[:x]])
Thread.new { Thread.current[:x] = :wr; Fiber.new { Thread.current[:x] = :wf; Process.wait(fork { show; GC.start; show; Fiber.new { show; Thread.main[:x] = :in; show }.resume; show }) }.resume; show }.join
Fiber.new { Thread.current[:x] = :mf; Thread.new { Thread.current[:x] = :wr; Process.wait(fork { show; GC.start; show }); Fiber.new { Thread.current[:x] = :wf; Process.wait(fork { show; GC.start; show }) }.resume }.join; show }.resume
Fiber.new { Thread.current[:x] = :mf; Process.wait(fork { show }) }.resume
show
