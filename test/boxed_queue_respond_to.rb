# respond_to? on a Queue or SizedQueue read back out of an Array
sq = [SizedQueue.new(2), 1][0]
q = [Queue.new, 1][0]
names = [:pop, :shift, :deq, :push, :<<, :enq, :close, :clear, :length, :size,
         :num_waiting, :empty?, :closed?, :freeze, :max]
p names.map { |m| sq.respond_to?(m) }
p names.map { |m| q.respond_to?(m) }
p [sq.respond_to?(:lock), q.respond_to?(:each), q.respond_to?(:max=)]
