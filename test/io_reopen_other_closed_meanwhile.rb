# IO#reopen(other) onto a stream of another access mode while a second
# thread closes other. The reopen read other's descriptor before it waited
# for the handle's own uses to end, so the close could come in between: the
# reopen then took a closed descriptor (Errno::EBADF, and the handle was
# left closed) or a number the next open had been given. Now the reopen
# takes other's file or raises IOError for the closed stream, as CRuby's
# does. The race does not come every time; a thousand rounds met it a few
# dozen times before the fix.
ENV["SPINEL_WORKERS"] ||= "2"
require "tmpdir"

Dir.mktmpdir do |dir|
  src = File.join(dir, "src")
  dst = File.join(dir, "dst")
  File.write(src, "from src\n")
  bad = []
  1000.times do |i|
    f = File.open(src, "r")
    other = File.open(dst, "w")
    go = false
    t = Thread.new { Thread.pass until go; other.close }
    go = true
    begin
      f.reopen(other)
    rescue IOError
    rescue SystemCallError => e
      bad << "#{i}: #{e.class}"
    end
    t.join
    bad << "#{i}: the reopened handle was left closed" if f.closed?
    f.close unless f.closed?
    other.close unless other.closed?
  end
  puts "bad: #{bad.size}"
  bad.first(3).each { |b| puts b }
end
