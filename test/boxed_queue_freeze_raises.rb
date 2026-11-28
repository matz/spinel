# Queue#freeze raises TypeError (a frozen queue could never be pushed to
# again), on a Queue held boxed as on a typed one; the queue stays unfrozen.
q = Queue.new
q = [1, 2] if ARGV.size > 99
begin
  q.freeze
rescue TypeError => e
  p e.class
end
p q.frozen?
sq = SizedQueue.new(2)
sq = "s" if ARGV.size > 99
begin
  sq.freeze
rescue TypeError => e
  p e.class
end
