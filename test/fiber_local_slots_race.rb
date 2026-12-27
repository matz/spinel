# reads and writes of the slots of a thread whose Fibers come and go
t = Thread.new do
  n = 0
  loop do
    Fiber.new { Thread.current[:x] = "v" * 50; Thread.pass; Thread.current[:y] = "y" * 30 }.resume
    GC.start if (n += 1) % 200 == 0
  end
end
bad = Hash.new(0)
20_000.times do
  bad[:keys] += 1 unless (t.keys - [:x, :y]).empty?
  v = t[:x]
  bad[:get] += 1 unless v.nil? || v == "v" * 50
  w = t.fetch(:x, "d")
  bad[:fetch] += 1 unless w == "d" || w == "v" * 50
end
p bad
# keys come and go, and the table grows, while others read and write it
u = Thread.new do
  loop do
    Fiber.new do
      40.times { |i| Thread.current[:"k#{i}"] = "v#{i}" * 8 }
      40.times { |i| Thread.current[:"k#{i}"] = nil if i.odd? }
      Thread.pass
    end.resume
  end
end
names = 40.times.map { |i| :"k#{i}" }
want = 40.times.map { |i| "v#{i}" * 8 }
wrong = 0
10_000.times do |n|
  wrong += 1 unless (u.keys - names - [:w]).empty?
  i = n % 40
  v = u[names[i]]
  wrong += 1 unless v.nil? || v == want[i]
  u[:w] = n
  GC.start if n % 1000 == 0
end
p wrong
exit!
