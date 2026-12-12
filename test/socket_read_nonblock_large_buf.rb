# Socket read_nonblock across stack (<= 1024), TLS scratch (64 KiB..256 KiB),
# and heap (> 256 KiB) buffer tiers, plus concurrent write_nonblock across
# multiple socket pairs.
require "socket"
require "io/nonblock"

# 1. Exercise all three buffer tiers and EAGAIN polls with and without outbuf.
r, w = UNIXSocket.pair
p r.read_nonblock(65_536, exception: false)
buf = String.new(encoding: Encoding::BINARY)
p r.read_nonblock(65_536, buf, exception: false)

w.write_nonblock("abc")
p [r.read_nonblock(512, exception: false), r.read_nonblock(512, exception: false)]

payload_64k = "a" * 80_000
t = Thread.new do
  off = 0
  while off < payload_64k.bytesize
    n = w.write_nonblock(payload_64k.byteslice(off, payload_64k.bytesize - off), exception: false)
    if n == :wait_writable
      IO.select(nil, [w])
    else
      off += n
    end
  end
end

got = 0
while got < payload_64k.bytesize
  s = r.read_nonblock(65_536, buf, exception: false)
  if s == :wait_readable
    IO.select([r])
  else
    got += s.bytesize
  end
end
t.join
p got == payload_64k.bytesize

# Heap tier (> 256 KiB request length)
w.write_nonblock("heap-tier")
p r.read_nonblock(300_000, exception: false)
r.close
w.close

# 2. Concurrent write_nonblock/read_nonblock across 4 pairs in parallel.
threads = 4.times.map do |idx|
  Thread.new do
    a, b = UNIXSocket.pair
    msg = ("0".ord + idx).chr * 4096
    ok = true
    50.times do
      off = 0
      while off < msg.bytesize
        n = b.write_nonblock(msg.byteslice(off, msg.bytesize - off), exception: false)
        if n == :wait_writable
          IO.select(nil, [b])
        else
          off += n
        end
      end
      acc = String.new(encoding: Encoding::BINARY)
      while acc.bytesize < msg.bytesize
        chunk = a.read_nonblock(65_536, exception: false)
        if chunk == :wait_readable
          IO.select([a])
        else
          acc << chunk
        end
      end
      ok &&= acc == msg
    end
    a.close
    b.close
    ok
  end
end
p threads.map(&:value)

# 3. Concurrent IO#write, write_nonblock, and O_NONBLOCK toggling on a dup.
e, f = UNIXSocket.pair
g = f.dup
stop = false
tog = Thread.new do
  i = 0
  until stop
    g.nonblock = (i += 1).odd?
    Thread.pass
  end
end
bw = Thread.new do
  chunk = "b" * 1024
  sent = 0
  until stop
    sent += f.write(chunk)
    Thread.pass
  end
  sent
end
nb_sent = 0
got = 0
20.times do
  chunk = "n" * 16_384
  loop do
    n = f.write_nonblock(chunk, exception: false)
    break if n == :wait_writable
    nb_sent += n
  end
  while (s = e.read_nonblock(65_536, exception: false)).is_a?(String)
    got += s.bytesize
  end
end
stop = true
# Drain while bw finishes any in-flight blocking write.
drain = Thread.new do
  extra = 0
  until bw.join(0.01)
    while (s = e.read_nonblock(65_536, exception: false)).is_a?(String)
      extra += s.bytesize
    end
  end
  while (s = e.read_nonblock(65_536, exception: false)).is_a?(String)
    extra += s.bytesize
  end
  extra
end
bw_sent = bw.value
got += drain.value
tog.join(5)
g.close
e.close
f.close
p got == nb_sent + bw_sent

# 4. Finalizers calling read_nonblock (same-size and > 64 KiB realloc size)
# while outer read_nonblock runs under GC pressure must not corrupt outer bytes.
def make_fin_proc(fr, fw, read_len, fill_byte)
  proc do
    begin
      fw.write_nonblock(fill_byte * 2048, exception: false)
      fr.read_nonblock(read_len, exception: false)
    rescue IOError
    end
  end
end

fr, fw = UNIXSocket.pair
or_sock, ow_sock = UNIXSocket.pair
outer_ok = true
outer_payload = ("Z" * 4096).b
20.times do |i|
  read_len = i.even? ? 65_536 : 131_072
  fill = i.even? ? "X" : "Y"
  obj = Object.new
  ObjectSpace.define_finalizer(obj, make_fin_proc(fr, fw, read_len, fill))
  obj = nil
  # Allocate garbage and trigger GC around outer read_nonblock.
  garbage = Array.new(200) { "g" * 512 }
  garbage = nil
  ow_sock.write_nonblock(outer_payload)
  GC.start if (i % 4) == 0
  chunk = or_sock.read_nonblock(65_536, exception: false)
  outer_ok &&= (chunk == outer_payload)
end
GC.start
fr.close
fw.close
or_sock.close
ow_sock.close
p outer_ok
