# Threads read and write ENV at once: no read misses a variable that stays
# set, and a child process gets a whole environment.
ENV["SP_STAYS"] = "here"
done = false
readers = 3.times.map do
  Thread.new do
    bad = 0
    until done
      50.times do
        bad += 1 unless ENV["SP_STAYS"] == "here"
        bad += 1 unless ENV.key?("SP_STAYS") && ENV.fetch("SP_STAYS", nil) == "here"
      end
      bad += 1 unless ENV.to_h["SP_STAYS"] == "here"
      bad += 1 unless Time.at(0).utc.year == 1970 && Time.at(86_400 * 30).year == 1970
    end
    bad
  end
end
writers = 3.times.map do |t|
  Thread.new { 1000.times { |i| ENV["SP_#{t}_#{i}"] = "v" * (i % 40) }; :ok }
end
spawned = 5.times.map { |i| system({ "SP_CHILD" => i.to_s }, "test \"$SP_STAYS$SP_CHILD\" = here#{i}") }
p writers.map(&:value), spawned
done = true
p readers.sum(&:value)
p 3.times.sum { |t| 1000.times.count { |i| ENV["SP_#{t}_#{i}"] == "v" * (i % 40) } }

# one of the threads that delete a name gets its value
ENV["SP_ONCE"] = "1"
p 6.times.map { Thread.new { ENV.delete("SP_ONCE") } }.map(&:value).compact

long = "x" * 3000
ENV["SP_LONG"] = long
p ENV["SP_LONG"] == long, ENV["SP_LONG"].frozen?, ENV.delete("SP_LONG") == long, ENV["SP_LONG"]

# a forked child reads and writes its own
busy = Thread.new { 2000.times { ENV["SP_BUSY"] = "b" } }
codes = 5.times.map do
  pid = fork do
    ENV["SP_IN_CHILD"] = "1"
    exit!(ENV["SP_IN_CHILD"] == "1" && ENV["SP_STAYS"] == "here" ? 7 : 1)
  end
  Process.wait(pid)
  $?.exitstatus
end
busy.join
p codes, ENV["SP_IN_CHILD"]
