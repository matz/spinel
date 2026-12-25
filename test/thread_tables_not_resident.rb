# An idle system thread keeps only the memory it uses: its root and handler
# stacks, 1.1 MB, stay out of the resident set until something is pushed there.
# Counted where Linux reports it; elsewhere there is nothing to read.
status = File.exist?("/proc/self/status")
threads = 8.times.map { Thread.new { sleep 0.3 } }
sleep 0.1
within = true
if status
  lines = File.read("/proc/self/status").lines
  anon = lines.find { |line| line.start_with?("RssAnon:") }
  count = lines.find { |line| line.start_with?("Threads:") }
  within = anon.split[1].to_i < 4096 + count.split[1].to_i * 640 if anon && count
end
threads.each(&:join)
puts within ? "ok" : "too much memory for idle threads"
