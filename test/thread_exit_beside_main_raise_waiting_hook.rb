# A raise that waited behind an exit must not come up inside an at_exit hook that waits.
at_exit do
  sleep 0.01
  puts "at_exit ran"
end

m = Thread.current
t1 = Thread.new { exit 4 }
t2 = Thread.new do
  while t1.alive?
  end
  m.raise("boom")
end

begin
  while t2.alive?
  end
  sleep 0.05
rescue RuntimeError => e
  puts "rescued #{e.message}"
end
puts "must not print"
