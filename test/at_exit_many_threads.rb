# Concurrent at_exit registration from multiple threads growing the hook table
# past 16 and 256 entries while triggering GC safepoints.
$seen = {}
at_exit do
  puts "count=#{$seen.size}"
end

threads = 4.times.map do |t|
  Thread.new do
    80.times do |i|
      key = "t#{t}_#{i}"
      at_exit { $seen[key] = true }
      GC.start if i % 25 == 0
    end
  end
end
threads.each(&:join)
GC.start
