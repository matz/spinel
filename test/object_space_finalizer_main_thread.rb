# The finalizers of the main thread and of its first Fiber wait for the exit:
# both live as long as the program.
ran = []
finalizer = ->(tag) { proc { |_id| ran << tag } }
ObjectSpace.define_finalizer(Thread.current, finalizer.(:thread))
ObjectSpace.define_finalizer(Fiber.current, finalizer.(:fiber))
other = Thread.new do
  ObjectSpace.define_finalizer(Thread.current, finalizer.(:other_thread))
  ObjectSpace.define_finalizer(Fiber.current, finalizer.(:other_fiber))
  GC.start
  ran.dup
end
p other.value
3.times do
  5000.times { Object.new.to_s }
  GC.start
end
p ran - [:other_thread, :other_fiber]
ObjectSpace.define_finalizer(Thread.current, proc { |_id| puts "at exit" })
puts "end"
