# Raises other threads queue on the main thread are raised each in turn.
m = Thread.main
got = []
4.times do
  begin
    Thread.handle_interrupt(RuntimeError => :never) do
      if got.empty?
        t = Thread.new { m.raise("one"); m.raise("two"); m.raise("three") }
        t.join
      end
    end
    Thread.pass
    sleep 0.05
    got << "none"
  rescue => e
    got << "#{e.class}:#{e.message}"
  end
end
p got
