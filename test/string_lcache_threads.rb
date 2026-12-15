# Cross-thread coherence of SP_STR_SIZE_ASCII7 and sp_str_lcache for mutable
# 0xfe and 0xfd strings under SP_THREADS (issue #14977).

def fresh_io_str(src)
  r, w = IO.pipe
  w.write(src)
  w.close
  s = r.read
  r.close
  s
end

def try_op
  yield
rescue ArgumentError => e
  [:arg_err, e.message]
end

# 1. 0xfd ASCII string: stamp ASCII7 via length + slice, then mutate to invalid UTF-8 on another thread
mu = Mutex.new
fd_ascii = +""
fd_ascii << fresh_io_str("GET /items/42 HTTP/1.1")
p [:fd_ascii_before, fd_ascii.length, fd_ascii.valid_encoding?, fd_ascii[4, 9], fd_ascii.index("HTTP", 4)]
Thread.new do
  mu.synchronize do
    fd_ascii.setbyte(0, 0xFF)
  end
end.join
mu.synchronize do
  p [:fd_ascii_after, fd_ascii.length, fd_ascii.valid_encoding?, fd_ascii[1, 3], try_op { fd_ascii.codepoints }, fd_ascii.scrub("?")[0, 4]]
end

# 2. 0xfd non-ASCII valid UTF-8: populate TLS lcache, mutate via setbyte and << on another thread
fd_utf8 = +""
fd_utf8 << "日本語テスト"
p [:fd_utf8_before, fd_utf8.length, fd_utf8.valid_encoding?, fd_utf8[3, 3], fd_utf8.index("テ", 1)]
Thread.new do
  mu.synchronize do
    fd_utf8 << "追加"
  end
end.join
mu.synchronize do
  p [:fd_utf8_append, fd_utf8.length, fd_utf8.valid_encoding?, fd_utf8[6, 2]]
end
Thread.new do
  mu.synchronize do
    fd_utf8.setbyte(0, 0xFF)
  end
end.join
mu.synchronize do
  p [:fd_utf8_broken, fd_utf8.length, fd_utf8.valid_encoding?, try_op { fd_utf8.codepoints }, fd_utf8.scrub("?")[0, 5]]
end

# 3. 0xfd force_encoding BINARY -> UTF-8 across threads with intervening setbyte
fd_enc = +""
fd_enc << "あいう"
p [:fd_enc_before, fd_enc.length, fd_enc.valid_encoding?]
Thread.new do
  mu.synchronize do
    fd_enc.force_encoding("BINARY")
    fd_enc.setbyte(0, 0xFF)
    fd_enc.force_encoding("UTF-8")
  end
end.join
mu.synchronize do
  p [:fd_enc_after, fd_enc.length, fd_enc.valid_encoding?, try_op { fd_enc.codepoints }]
end

# 4. 0xfe ASCII string (stamped via cold byte_offset without prior .length) mutated via setbyte on another thread
fe_ascii = fresh_io_str("Host: bench.local:3000\r\nAccept: */*\r\n")
m = /([A-Za-z]+):\s*([^\r\n]+)/.match(fe_ascii, 24)
p [:fe_cold_match, m[1], m[2], m.begin(1), m.end(2)]
Thread.new do
  mu.synchronize do
    fe_ascii.setbyte(0, 0xFF)
  end
end.join
mu.synchronize do
  p [:fe_after, fe_ascii.length, fe_ascii.valid_encoding?, try_op { fe_ascii.codepoints }, fe_ascii.scrub("?")[0, 5]]
end

# 5. 0xfe non-ASCII UTF-8 string cached in TLS lcache, mutated via setbyte on another thread
fe_utf8 = fresh_io_str("あいうえお")
p [:fe_utf8_before, fe_utf8.length, fe_utf8.valid_encoding?, fe_utf8[2, 2]]
Thread.new do
  mu.synchronize do
    fe_utf8.setbyte(0, 0xFF)
  end
end.join
mu.synchronize do
  p [:fe_utf8_after, fe_utf8.length, fe_utf8.valid_encoding?, try_op { fe_utf8.codepoints }]
end

# 6. 0xfd growth past inline capacity while shared across threads
fd_grow = +""
fd_grow << "αβγδε"
p [:fd_grow_before, fd_grow.length, fd_grow[2, 2]]
Thread.new do
  mu.synchronize do
    fd_grow << ("ζ" * 200)
  end
end.join
mu.synchronize do
  p [:fd_grow_after, fd_grow.length, fd_grow[0, 5], fd_grow[200, 5]]
end

# 7. Concurrent read-only access to unmarked 0xfe ASCII & UTF-8 strings across 4 threads
shared_a = fresh_io_str("GET /items/42 HTTP/1.1\r\nHost: bench.local\r\n\r\n")
shared_u = fresh_io_str("商品名: コーヒー豆 (250g) — エチオピア")
res = 4.times.map do
  Thread.new do
    s = 0
    200.times do
      s += shared_a.length + shared_a[4, 9].length + shared_a.index("Host", 10)
      s += shared_u.length + shared_u[5, 5].length + shared_u.index("豆", 2)
    end
    s
  end
end.map(&:value)
p [:concurrent_reads, res.uniq]
