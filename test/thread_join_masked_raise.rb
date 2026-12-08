# Inside Thread.handle_interrupt(Object => :never), a #raise aimed at the
# joining thread woke its join, which returned with the joined thread still
# alive. The raise stays pending and the join waits on, as CRuby's does; the
# raise comes up at the block's end.
def run(label)
  m = Thread.current
  begin
    Thread.handle_interrupt(Object => :never) do
      t = Thread.new do
        m.raise("boom #{label}")
        Thread.pass until m.stop?
        :done
      end
      Thread.pass until Thread.pending_interrupt?
      r = yield t
      puts "#{label}: #{r.inspect} alive=#{t.alive?}"
    end
    puts "must not print"
  rescue RuntimeError => e
    puts "rescued #{e.message}"
  end
end
run("join") { |t| t.join.equal?(t) }
run("join limit") { |t| t.join(30).equal?(t) }
run("value") { |t| t.value }

# the same with a thread other than main joining
def run_in_thread(label)
  q = Queue.new
  w = Thread.new do
    me = Thread.current
    begin
      Thread.handle_interrupt(Object => :never) do
        t = Thread.new do
          me.raise("boom #{label}")
          Thread.pass until me.stop?
          :done
        end
        Thread.pass until Thread.pending_interrupt?
        r = yield t
        q << "#{label}: #{r.inspect} alive=#{t.alive?}"
      end
      q << "must not print"
    rescue RuntimeError => e
      q << "rescued #{e.message}"
    end
  end
  w.join
  puts q.pop
  puts q.pop
end
run_in_thread("thread join") { |t| t.join.equal?(t) }
run_in_thread("thread join limit") { |t| t.join(30).equal?(t) }
run_in_thread("thread value") { |t| t.value }
