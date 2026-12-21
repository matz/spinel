# IO#reopen(other) onto a stream of another access mode while a second
# thread closes other. The reopen read other's descriptor before it waited
# for the handle's own uses to end, so the close could come in between: the
# reopen then took a closed descriptor (Errno::EBADF, and the handle was
# left closed) or a number the next open had been given. Now the reopen
# takes other's file or raises IOError for the closed stream, as CRuby's
# does, and other's buffered output is flushed under the same use. The
# race does not come every time; a thousand rounds met it hundreds of
# times before the fix.
ENV["SPINEL_WORKERS"] ||= "2"
require "tmpdir"

Dir.mktmpdir do |dir|
  src = File.join(dir, "src")
  dst = File.join(dir, "dst")
  File.write(src, "from src\n")
  decoy = File.join(dir, "decoy")
  bad = []
  1000.times do |i|
    f = File.open(src, "r")
    other = File.open(dst, "w")
    go = false
    # the closer then opens a file of its own, kept open to the end of the
    # round, so the number other's close frees is likely given to it
    t = Thread.new { Thread.pass until go; other.close; File.open(decoy, "w") }
    go = true
    reopened = false
    begin
      f.reopen(other)
      reopened = true
    rescue IOError
    rescue SystemCallError => e
      bad << "#{i}: #{e.class}"
    end
    held = t.value
    bad << "#{i}: the reopened handle was left closed" if f.closed?
    # a reopen that returned writes to other's file, not to whatever file
    # took the number meanwhile
    if reopened && !f.closed?
      f.write("round #{i}\n")
      f.flush
      bad << "#{i}: the reopened handle writes to another file" unless File.read(dst) == "round #{i}\n"
    end
    held.close
    f.close unless f.closed?
    other.close unless other.closed?
  end
  puts "bad: #{bad.size}"
  bad.first(3).each { |b| puts b }

  # what other buffered reaches its file in the reopen, as CRuby's reopen
  # flushes it: read while other is still open, whose close would flush it
  f = File.open(src, "r")
  other = File.open(dst, "w")
  other.write("buffered")
  f.reopen(other)
  puts "flushed: #{File.read(dst)}"
  f.close
  other.close
end
