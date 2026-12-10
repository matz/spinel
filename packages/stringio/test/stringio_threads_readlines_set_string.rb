# Concurrent StringIO#readlines and StringIO#string= across threads:
# a shared start gate launches readers and writers together, and writers keep
# alternating small (<= 4 KB) and large (> 4 KB) buffers until every reader
# has observed coherent non-empty snapshots of both.
require "stringio"
ENV["SPINEL_WORKERS"] = "4"

short_str = "a\nb\n"
long_line = "L" + ("x" * 200) + "\n"
long_str = long_line * 30 # > 4096 bytes

io = StringIO.new(long_str.dup)
ready_q = Queue.new
go_q = Queue.new
state_mu = Mutex.new
done = false

writers = (0...2).map do |n|
  Thread.new do
    ready_q << true
    go_q.pop
    i = 0
    loop do
      break if (i & 7) == 0 && state_mu.synchronize { done }
      io.string = (n == 0 ? (i & 1) == 0 : (i % 3) == 0) ? short_str.dup : long_str.dup
      i += 1
      Thread.pass
    end
  end
end

readers = (0...2).map do
  Thread.new do
    ready_q << true
    go_q.pop
    local_ok = true
    short_seen = 0
    long_seen = 0
    i = 0
    while i < 400 || short_seen == 0 || long_seen == 0
      lines = io.readlines
      unless lines.empty?
        if lines.length == 2
          local_ok = false unless lines[0] == "a\n" && lines[1] == "b\n"
          short_seen += 1
        elsif lines.length == 30
          j = 0
          while j < 30
            local_ok = false unless lines[j] == long_line
            j += 1
          end
          long_seen += 1
        else
          local_ok = false
        end
      end
      i += 1
      Thread.pass if (i % 7) == 0
    end
    [local_ok, short_seen, long_seen]
  end
end

# Open the start gate once all 4 threads are ready
4.times { ready_q.pop }
4.times { go_q << true }

ok = true
readers.each do |t|
  res = t.value
  local_ok = res[0]
  short_seen = res[1]
  long_seen = res[2]
  ok = false unless local_ok && short_seen > 0 && long_seen > 0
end
state_mu.synchronize { done = true }
writers.each(&:join)

raise "concurrent StringIO readlines/string= verification failed" unless ok
puts "concurrent_ok=#{ok}"

# Deterministic lineno & eof? checks on small and large (>4KB) buffers
s1 = StringIO.new("one\ntwo\nthree")
r1 = s1.readlines
puts "small=#{r1.length}:#{s1.lineno}:#{s1.eof?}:#{s1.pos == s1.size}"

s2 = StringIO.new(long_str.dup)
r2 = s2.readlines
puts "large=#{r2.length}:#{s2.lineno}:#{s2.eof?}:#{s2.pos == s2.size}"

s2.string = "alpha\nbeta\n"
r3 = s2.readlines
puts "reassigned=#{r3.inspect}:#{s2.lineno}:#{s2.eof?}"
