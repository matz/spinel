# the main thread's proc saves into a C method another Thread has open
require_relative 'rootsave'

pr = RootSave.keeper
ready = Queue.new
go = Queue.new
waiter = Thread.new { RootSave.await { ready << 1; go.pop } }
ready.pop
pr.call("s" + "")
50.times { GC.start; Array.new(2000) { "g" + "" } }
go << 1
p waiter.value
