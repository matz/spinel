# Raises other threads queue on the main thread are raised each in turn.
# The loop runs with the raises held (:never) and opens one :immediate
# window per turn inside the begin, so each raise arrives in a rescued
# region: a queued raise may be delivered at any point that checks for one,
# and a point between two turns would be outside every rescue.
m = Thread.main
got = []
Thread.handle_interrupt(RuntimeError => :never) do
  t = Thread.new { m.raise("one"); m.raise("two"); m.raise("three") }
  t.join
  4.times do
    begin
      Thread.handle_interrupt(RuntimeError => :immediate) do
        Thread.pass
        sleep 0.05
      end
      got << "none"
    rescue => e
      got << "#{e.class}:#{e.message}"
    end
  end
end
p got
