# Concurrent StringIO#readlines and StringIO#string= across threads:
# each readlines sees a coherent snapshot of whichever string was installed
# when it ran, never reading past the end of a replaced buffer, and never
# leaving corrupt lines or crashing across both small and large buffers.
require "stringio"
ENV["SPINEL_WORKERS"] = "4"

short_str = "a\nb\n"
long_line = "L" + ("x" * 200) + "\n"
long_str = long_line * 30 # > 4096 bytes

io = StringIO.new(long_str.dup)
ok = true

writers = (0...2).map do |n|
  Thread.new do
    i = 0
    while i < 400
      io.string = ((i + n) & 1) == 0 ? short_str.dup : long_str.dup
      i += 1
    end
  end
end

readers = (0...2).map do
  Thread.new do
    local_ok = true
    i = 0
    while i < 400
      lines = io.readlines
      unless lines.empty?
        if lines.length == 2
          local_ok = false unless lines[0] == "a\n" && lines[1] == "b\n"
        elsif lines.length == 30
          j = 0
          while j < 30
            local_ok = false unless lines[j] == long_line
            j += 1
          end
        else
          local_ok = false
        end
      end
      i += 1
    end
    local_ok
  end
end

writers.each(&:join)
readers.each do |t|
  ok = false unless t.value
end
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
