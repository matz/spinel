# Edge tests for Round-2 PR 7:
# - Single-lookup Socket.getaddrinfo + numeric-IP fast path (inet_pton)
# - Lock-free MSG_DONTWAIT in read_nonblock / write_nonblock
# - Direct caller-buffer reuse in IO#readpartial(n, outbuf) / sysread(n, outbuf)
# - memchr-accelerated multi-byte StringIO#gets
require "socket"
require "stringio"
require "tmpdir"

# --- 1. Socket.getaddrinfo, pack_sockaddr_in, UDPSocket, error parity ---

gai_v4 = Socket.getaddrinfo("127.0.0.1", 80)
p [:gai_v4, gai_v4.size >= 1, gai_v4.all? { |r| r[0] == "AF_INET" && r[1] == 80 && r[3] == "127.0.0.1" }]

gai_v4_tcp = Socket.getaddrinfo("127.0.0.1", 80, Socket::AF_INET, Socket::SOCK_STREAM)
p [:gai_v4_tcp, gai_v4_tcp.size, gai_v4_tcp[0][0], gai_v4_tcp[0][1], gai_v4_tcp[0][3], gai_v4_tcp[0][5] == Socket::SOCK_STREAM]

gai_v6_tcp = Socket.getaddrinfo("::1", 80, Socket::AF_INET6, Socket::SOCK_STREAM)
p [:gai_v6_tcp, gai_v6_tcp.size, gai_v6_tcp[0][0], gai_v6_tcp[0][1], gai_v6_tcp[0][3], gai_v6_tcp[0][5] == Socket::SOCK_STREAM]

gai_local = Socket.getaddrinfo("localhost", 80)
p [:gai_local, gai_local.size >= 1, gai_local.all? { |r| (r[0] == "AF_INET" || r[0] == "AF_INET6") && r[1] == 80 && r[3].is_a?(String) && !r[3].empty? }]

p4 = Socket.pack_sockaddr_in(80, "127.0.0.1")
p [:pack_v4, p4.bytesize, p4.encoding == Encoding::ASCII_8BIT, Socket.unpack_sockaddr_in(p4), p4 == Addrinfo.tcp("127.0.0.1", 80).to_sockaddr]

p6 = Socket.pack_sockaddr_in(80, "::1")
p [:pack_v6, p6.bytesize, p6.encoding == Encoding::ASCII_8BIT, Socket.unpack_sockaddr_in(p6), p6 == Addrinfo.tcp("::1", 80).to_sockaddr]

p0 = Socket.pack_sockaddr_in(0, "0.0.0.0")
p [:pack_zero, p0.bytesize, Socket.unpack_sockaddr_in(p0)]

# UDPSocket send/recv to numeric "127.0.0.1"
u_srv = UDPSocket.new
u_srv.bind("127.0.0.1", 0)
u_port = u_srv.addr[1]
u_cli = UDPSocket.new
u_cli.send("udp-fast-path", 0, "127.0.0.1", u_port)
data, sender = u_srv.recvfrom(64)
p [:udp_roundtrip, data, sender[3] == "127.0.0.1"]
u_cli.close
u_srv.close

# Invalid host / family mismatch / invalid port error parity
begin
  Socket.getaddrinfo("a..b", 80)
  p [:bad_host_gai, :none]
rescue Socket::ResolutionError => e
  p [:bad_host_gai, e.is_a?(SocketError), e.error_code != 0]
end

begin
  Socket.pack_sockaddr_in(80, "a..b")
  p [:bad_host_pack, :none]
rescue Socket::ResolutionError => e
  p [:bad_host_pack, e.is_a?(SocketError), e.error_code != 0]
end

begin
  Socket.getaddrinfo("::1", 80, Socket::AF_INET)
  p [:fam_mismatch, :none]
rescue SocketError => e
  p [:fam_mismatch, e.is_a?(SocketError)]
end

begin
  u_err = UDPSocket.new(Socket::AF_INET)
  u_err.send("x", 0, "::1", 9999)
  p [:udp_fam_mismatch, :none]
rescue SocketError => e
  p [:udp_fam_mismatch, e.is_a?(SocketError)]
ensure
  u_err.close if u_err && !u_err.closed?
end

begin
  Socket.getaddrinfo("127.0.0.1", -1)
  p [:neg_port, :none]
rescue SocketError => e
  p [:neg_port, e.is_a?(SocketError)]
end

# --- 2. File#readpartial(n, outbuf) & IO.pipe readpartial(65536, outbuf) ---

file_payload = ("0123456789abcdef" * 4096) + "TAIL"
Dir.mktmpdir("spinel_r2_7_edge_") do |dir|
  tmp_path = File.join(dir, "fixture.bin")
  File.binwrite(tmp_path, file_payload)
  File.open(tmp_path, "rb") do |f|
    buf = +"seed"
    oid = buf.object_id
    r1 = f.readpartial(65536, buf)
    p [:file_rp_big, r1.object_id == oid, buf.bytesize, buf.encoding == Encoding::UTF_8, buf[0, 16]]

    r2 = f.readpartial(65536, buf)
    p [:file_rp_tail, r2.object_id == oid, buf, buf.encoding == Encoding::UTF_8]

    begin
      f.readpartial(65536, buf)
      p [:file_rp_eof, :none]
    rescue EOFError
      p [:file_rp_eof, buf.object_id == oid, buf, buf.bytesize]
    end

    # Binary encoding preservation + stdio pending drain (ungetc)
    f.rewind
    bbuf = +"xx".b
    boid = bbuf.object_id
    first_byte = f.getbyte
    f.ungetbyte(first_byte)
    r3 = f.readpartial(16, bbuf)
    p [:file_rp_unget, r3.object_id == boid, bbuf.encoding == Encoding::ASCII_8BIT, bbuf]

    # Zero-length readpartial(0, buf)
    r0 = f.readpartial(0, bbuf)
    p [:file_rp_zero, r0.object_id == boid, bbuf, bbuf.encoding == Encoding::ASCII_8BIT]

    # Frozen outbuf raises FrozenError without consuming stream
    frozen_buf = "frozen".freeze
    pos_before = f.pos
    begin
      f.readpartial(4, frozen_buf)
      p [:file_rp_frozen, :none]
    rescue FrozenError
      p [:file_rp_frozen, f.pos == pos_before]
    end
  end
end

# IO.pipe readpartial(65536, outbuf): direct reuse across park + small/large + EOF + frozen
pr, pw = IO.pipe
sync_r, sync_w = IO.pipe
pbuf = +"init"
poid = pbuf.object_id
big_chunk = "P" * 40000
writer = Thread.new do
  pw.write("small-")
  pw.flush
  sync_r.read(1)
  sync_r.close
  pw.write(big_chunk)
  pw.close
end

s1 = pr.readpartial(65536, pbuf)
p [:pipe_rp_1, s1.object_id == poid, pbuf, pbuf.encoding == Encoding::UTF_8]
sync_w.write("x")
sync_w.close

total_big = 0
all_same_oid = true
while total_big < big_chunk.bytesize
  res = pr.readpartial(65536, pbuf)
  all_same_oid = false unless res.object_id == poid
  total_big += pbuf.bytesize
end
p [:pipe_rp_big, all_same_oid, total_big == big_chunk.bytesize, pbuf.encoding == Encoding::UTF_8]

writer.join
begin
  pr.readpartial(65536, pbuf)
  p [:pipe_rp_eof, :none]
rescue EOFError
  p [:pipe_rp_eof, pbuf.object_id == poid, pbuf, pbuf.bytesize]
end

begin
  pr.readpartial(65536, "nope".freeze)
  p [:pipe_rp_frozen, :none]
rescue FrozenError
  p [:pipe_rp_frozen, true]
end
pr.close

# read_nonblock / write_nonblock on TCPServer/TCPSocket + UNIXSocket pair + IO.pipe
srv = TCPServer.new("127.0.0.1", 0)
tport = srv.addr[1]
cli = TCPSocket.new("127.0.0.1", tport)
acc = srv.accept

p [:tcp_rnb_empty, acc.read_nonblock(16, exception: false)]
wn = cli.write_nonblock("hello-tcp-nb", exception: false)
p [:tcp_wnb, wn]
IO.select([acc], nil, nil, 2)
p [:tcp_rnb_data, acc.read_nonblock(64, exception: false)]
cli.close
IO.select([acc], nil, nil, 2)
p [:tcp_rnb_eof, acc.read_nonblock(16, exception: false)]
acc.close
srv.close

u1, u2 = UNIXSocket.pair
p [:unix_rnb_empty, u2.read_nonblock(16, exception: false)]
p [:unix_wnb, u1.write_nonblock("unix-nb", exception: false)]
IO.select([u2], nil, nil, 2)
p [:unix_rnb_data, u2.read_nonblock(64, exception: false)]
u1.close
p [:unix_rnb_eof, u2.read_nonblock(16, exception: false)]
u2.close

# Non-socket (pipe) read_nonblock / write_nonblock fallback
npr, npw = IO.pipe
p [:pipe_rnb_empty, npr.read_nonblock(16, exception: false)]
p [:pipe_wnb, npw.write_nonblock("pipe-nb", exception: false)]
p [:pipe_rnb_data, npr.read_nonblock(16, exception: false)]
npw.close
p [:pipe_rnb_eof, npr.read_nonblock(16, exception: false)]
npr.close

# --- 3. StringIO#gets multi-byte memchr fast path ---

s1 = StringIO.new("line1\r\nline2\r\nlast")
p [:sio_crlf, s1.gets("\r\n"), s1.gets("\r\n"), s1.gets("\r\n"), s1.gets("\r\n")]

s2 = StringIO.new("line1\r\nline2\r\n")
p [:sio_crlf_chomp, s2.gets("\r\n", chomp: true), s2.gets("\r\n", chomp: true), s2.gets("\r\n", chomp: true)]

s3 = StringIO.new("alphaENDbetaENDENDgamma")
p [:sio_end, s3.gets("END"), s3.gets("END"), s3.gets("END"), s3.gets("END"), s3.gets("END")]

s4 = StringIO.new("hdr1\r\nhdr2\r\n\r\nbody\r\n\r\n")
p [:sio_hdr, s4.gets("\r\n\r\n"), s4.gets("\r\n\r\n", chomp: true), s4.gets("\r\n\r\n")]

# Overlapping prefix match ("aab" in "aaab")
s5 = StringIO.new("aaabREST")
p [:sio_overlap, s5.gets("aab"), s5.gets("aab")]

# Embedded NULs in data and separator
s6 = StringIO.new("ab\x00cd\x00\x00ef\x00\x00".b)
p [:sio_nul, s6.gets("\x00\x00".b), s6.gets("\x00\x00".b, chomp: true), s6.gets("\x00\x00".b)]

# Long line without separator (> 4KB)
long_str = ("Z" * 5000) + "\rX" + ("Y" * 5000)
s7 = StringIO.new(long_str)
got_long = s7.gets("\r\n")
p [:sio_long_nosep, got_long.bytesize, got_long == long_str, s7.gets("\r\n")]

# Exact separator alone with/without chomp
s8 = StringIO.new("END")
p [:sio_exact_nochomp, s8.gets("END"), s8.gets("END")]
s9 = StringIO.new("END")
p [:sio_exact_chomp, s9.gets("END", chomp: true), s9.gets("END", chomp: true)]
