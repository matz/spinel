# a Thread held in a local the program also writes another value (so the
# Thread is boxed): keys, fetch and the thread_variable methods answer as on a
# typed Thread. They raised NoMethodError; a typed Thread had no fetch.
t = Thread.new { Thread.current[:w] = 3 }
t.join
p t.fetch(:w)
p t.fetch(:zz, 0)
begin
  t.fetch(:zz)
rescue KeyError => e
  p e.message
end
t = [1, 2] if ARGV.size > 99
p t[:w]
p t.key?(:w)
p t.keys
p t.fetch(:w)
p t.fetch(:zz, 0)
begin
  t.fetch(:zz)
rescue KeyError => e
  p e.message
end
p t.thread_variable_get(:v)
p t.thread_variable?(:v)
p t.thread_variable_set(:v, 9)
p t.thread_variable?(:v)
p t.thread_variable?(:q)
