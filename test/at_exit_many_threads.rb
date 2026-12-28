# Concurrent at_exit registration from multiple threads growing the hook table
# past 16 and 256 entries while triggering GC safepoints.
$seen = Hash.new(0)
at_exit do
  dups = $seen.count { |_, v| v != 1 }
  puts "count=#{$seen.size} dups=#{dups}"
end

threads = 4.times.map do |t|
  Thread.new do
    80.times do |i|
      key = "t#{t}_#{i}"
      at_exit { $seen[key] += 1 }
      GC.start if i % 25 == 0
    end
  end
end
threads.each(&:join)
GC.start
