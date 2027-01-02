# A write that only reaches the file at close fails there: the error must
# not be lost (RLIMIT_FSIZE stands in for a full disk).
Signal.trap("XFSZ", "IGNORE")
$limit = Process.getrlimit(:FSIZE)
def limit = Process.setrlimit(:FSIZE, 0, $limit[1])
def lift = Process.setrlimit(:FSIZE, *$limit)

def t(name)
  r = begin
    yield
  rescue SystemCallError => e
    [e.class, e.cause&.class]
  rescue ArgumentError, IOError => e
    [e.class]
  ensure
    lift
  end
  puts "#{name} #{r.inspect}"
end

P = "io_close_flush_error_#{Process.pid}.tmp"
Q = "#{P}.2"
def fresh = File.open(P, "w").tap { |f| f.write("abc") }

f = fresh
t("close") { limit; f.close }
t("closed?") { f.closed? }
t("close again") { f.close }
t("write after") { f.write("z") }

$io = nil
t("block") { File.open(P, "w") { |g| g.write("abc"); limit; :value } }
t("block raise") { File.open(P, "w") { |g| $io = g; g.write("abc"); limit; raise ArgumentError, "body" } }
t("block raise closed?") { $io.closed? }
t("block break") { [1].each { File.open(P, "w") { |g| g.write("abc"); limit; break :brk } } }
def leave = File.open(P, "w") { |g| $io = g; g.write("abc"); limit; return :ret }
t("block return") { leave }
t("block return closed?") { $io.closed? }
t("block throw") { catch(:k) { File.open(P, "w") { |g| g.write("abc"); limit; throw :k, :thrown } } }
t("append") { File.open(P, "a") { |g| g << "abc"; limit; :value } }

f = fresh
t("flush") { limit; f.flush; :flushed }
t("close after flush") { f.close }

f = fresh
t("close_write") { limit; f.close_write }
t("closed? after close_write") { f.closed? }

boxed = [fresh, 1][0]
t("boxed close") { limit; boxed.close }
f = fresh
t("send close") { limit; f.send(:close) }
f = fresh
t("each close") { limit; [f].each(&:close); :done }

t("File.write") { limit; File.write(P, "abc") }
t("File.binwrite") { limit; File.binwrite(P, "abc") }

File.write(Q, "abc" * 10)
t("copy_stream paths") { limit; IO.copy_stream(Q, P) }
g = File.open(P, "w")
t("copy_stream io") { limit; IO.copy_stream(Q, g) }
g.close

f = fresh
other = File.open(Q, "w")
t("reopen io") { limit; f.reopen(other); :reopened }
f.close
other.close
f = fresh
t("reopen path") { limit; f.reopen(Q, "w"); :reopened }
f.close

# a close that has nothing to write does not raise, even where the dup
# moved the position under what the handle had read
File.write(P, "one\ntwo\nthree\n")
f = File.open(P)
f.gets
g = f.dup
g.gets
t("close after dup") { f.close }
t("close dup") { g.close }

# an error the program has rescued is not raised again by the close: what
# a write past the buffer could not get out is gone
def rescued(name, sync = false)
  g = File.open(P, "w")
  g.sync = sync
  t("#{name} rescued") { limit; yield g }
  t("#{name} close") { limit; g.close }
end

File.write(Q, "abc" * 10)
rescued("large write") { |g| g.write("a" * 200_000) }
rescued("large puts") { |g| g.puts("a" * 200_000) }
rescued("large <<") { |g| g << "a" * 200_000 }
rescued("sync write", true) { |g| g.write("abc") }
rescued("sync puts", true) { |g| g.puts("abc") }
rescued("copy_stream") { |g| IO.copy_stream(Q, g) }
rescued("copy_stream length") { |g| IO.copy_stream(Q, g, 5) }
rescued("copy_stream offset") { |g| IO.copy_stream(Q, g, 5, 2) }
rescued("copy_stream file") { |g| File.open(Q) { |i| IO.copy_stream(i, g) } }
t("block after rescue") { File.open(P, "w") { |g| limit; begin; IO.copy_stream(Q, g, 5); rescue Errno::EFBIG; :rescued; end } }

# a source that is no IO is buffered, as IO#write is: the close raises
require "stringio"
rescued("copy_stream StringIO") { |g| IO.copy_stream(StringIO.new("abc"), g) }

# nor does a write smaller than the buffer go past it, after buffered data
rescued("small write") { |g| g.write("pp"); g.write("m" * 3000) }

File.delete(P, Q)
