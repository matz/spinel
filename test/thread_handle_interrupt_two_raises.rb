# Two raises of the running thread that a Thread.handle_interrupt mask holds
# both arrive, in order: the first as the block ends, the second at the
# thread's next blocking call.
class E1 < StandardError; end
class E2 < StandardError; end

log = []
begin
  Thread.handle_interrupt(Exception => :never) do
    Thread.current.raise(E1, "one")
    Thread.current.raise(E2, "two")
    log << :in_block
  end
  log << :after_block
rescue => e
  log << [e.class, e.message]
end
begin
  sleep 0.01
  log << :after_sleep
rescue => e
  log << [e.class, e.message]
end
log << :done
p log
