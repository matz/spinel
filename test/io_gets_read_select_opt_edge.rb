# frozen_string_literal: true
require "socket"
require "tmpdir"

base = "#{Dir.tmpdir}/sp_io_gets_read_select_edge_#{Process.pid}"
dir_path = "#{base}_dir"
f_lf = "#{base}_lf.txt"
f_crlf = "#{base}_crlf.txt"
f_para = "#{base}_para.txt"
f_nul = "#{base}_nul.bin"
f_utf8 = "#{base}_utf8.txt"
f_empty = "#{base}_empty.txt"
f_small = "#{base}_small.txt"
f_big = "#{base}_big.txt"

begin
  Dir.mkdir(dir_path)

  # 1. 0-arg File#gets & IO#readlines
  long_line = "x" * 700
  File.write(f_lf, "first\n#{long_line}\nlast")
  File.open(f_lf, "r") do |f|
    l1 = f.gets
    l2 = f.gets
    l3 = f.gets
    l4 = f.gets
    puts "lf_gets=#{l1.inspect},#{l2.bytesize},#{l3.inspect},#{l4.inspect},lineno=#{f.lineno}"
  end
  File.open(f_lf, "r") do |f|
    lines = f.readlines
    puts "lf_readlines=#{lines.size},#{lines[0].inspect},#{lines[1].bytesize},#{lines[2].inspect}"
  end

  # Pipe readlines
  r, w = IO.pipe
  w.write("p1\np2\np3")
  w.close
  puts "pipe_readlines=#{r.readlines.inspect}"
  r.close

  # 2. File#gets("\r\n") and chomp: true (including bare \n, bare \r, empty \r\n, >512B, EOF)
  File.write(f_crlf, "alpha\r\nbare\nlf\rand\r\n\r\n#{long_line}\r\ntail_no_crlf")
  File.open(f_crlf, "r") do |f|
    out = []
    while (l = f.gets("\r\n"))
      out << [l.bytesize, l.byteslice(0, 16), l.byteslice(-6, 6)]
    end
    puts "file_crlf=#{out.inspect},lineno=#{f.lineno}"
  end
  File.open(f_crlf, "r") do |f|
    out = []
    while (l = f.gets("\r\n", chomp: true))
      out << (l.bytesize > 32 ? "len:#{l.bytesize}" : l)
    end
    puts "file_crlf_chomp=#{out.inspect},lineno=#{f.lineno}"
  end

  # 3. IO.pipe gets("\r\n") and chomp: true, including chunk-boundary split of \r and \n
  r, w = IO.pipe
  t = Thread.new do
    w.write("chunk1\r")
    sleep 0.01
    w.write("\nbare\nline\r\n\r\n#{long_line}\r\npipe_eof")
    w.close
  end
  p_out = []
  while (l = r.gets("\r\n", chomp: true))
    p_out << (l.bytesize > 32 ? "len:#{l.bytesize}" : l)
  end
  t.join
  puts "pipe_crlf_chomp=#{p_out.inspect},lineno=#{r.lineno}"
  r.close

  # 4. Custom multi-byte delimiter ("END" and repeated "AA") on File and Pipe
  File.write(f_small, "fooENbarENDbazENDtail")
  File.open(f_small, "r") do |f|
    res = []
    while (l = f.gets("END"))
      res << l
    end
    puts "file_end=#{res.inspect}"
  end
  r, w = IO.pipe
  w.write("fooENbarENDbazENDtail")
  w.close
  res = []
  while (l = r.gets("END", chomp: true))
    res << l
  end
  puts "pipe_end_chomp=#{res.inspect}"
  r.close

  r, w = IO.pipe
  w.write("AAA")
  w.close
  puts "pipe_aa=#{r.gets("AA").inspect},#{r.gets("AA").inspect},#{r.gets("AA").inspect}"
  r.close

  # 5. Paragraph mode gets("") on File and Pipe (leading/multiple/trailing blank lines, chomp)
  File.write(f_para, "\n\npara1a\npara1b\n\n\n\npara2\n\npara3\n")
  File.open(f_para, "r") do |f|
    ps = []
    while (p1 = f.gets(""))
      ps << p1
    end
    puts "file_para=#{ps.inspect},lineno=#{f.lineno}"
  end
  File.open(f_para, "r") do |f|
    ps = []
    while (p1 = f.gets("", chomp: true))
      ps << p1
    end
    puts "file_para_chomp=#{ps.inspect},lineno=#{f.lineno}"
  end
  r, w = IO.pipe
  w.write("\n\npara1a\npara1b\n\n\n\npara2\n\npara3\n")
  w.close
  ps = []
  while (p1 = r.gets("", chomp: true))
    ps << p1
  end
  puts "pipe_para_chomp=#{ps.inspect},lineno=#{r.lineno}"
  r.close

  # Paragraph mode on all-newlines stream -> nil, lineno stays 0
  r, w = IO.pipe
  w.write("\n\n\n")
  w.close
  puts "pipe_para_blank=#{r.gets("").inspect},lineno=#{r.lineno}"
  r.close

  # 6. gets(nil) on File and Pipe (full, mid-file, EOF doesn't increment lineno)
  File.open(f_lf, "r") do |f|
    first = f.gets
    rest = f.gets(nil)
    eof = f.gets(nil)
    puts "file_gets_nil=#{first.inspect},rest_len=#{rest.bytesize},eof=#{eof.inspect},lineno=#{f.lineno}"
  end
  r, w = IO.pipe
  w.write("whole pipe content")
  w.close
  a = r.gets(nil)
  b = r.gets(nil)
  puts "pipe_gets_nil=#{a.inspect},#{b.inspect},lineno=#{r.lineno}"
  r.close

  # 7. gets(limit) and gets(sep, limit) with UTF-8 multi-byte boundary on File and Pipe
  # "abc" (3B) + "é" (2B: C3 A9) + "あ" (3B: E3 81 82) + "\n" + "z"
  utf8_str = "abc\u00e9\u3042\nz"
  File.write(f_utf8, utf8_str)
  File.open(f_utf8, "r") do |f|
    # limit 4 cuts inside "é" -> completes to 5 bytes "abcé"
    c1 = f.gets(4)
    # limit 2 cuts inside "あ" -> completes to 3 bytes "あ"
    c2 = f.gets(2)
    c3 = f.gets(5)
    c4 = f.gets(5)
    puts "file_utf8_lim=#{c1.inspect}(#{c1.bytesize}),#{c2.inspect}(#{c2.bytesize}),#{c3.inspect},#{c4.inspect}"
  end
  r, w = IO.pipe
  w.write(utf8_str)
  w.close
  c1 = r.gets(4)
  c2 = r.gets(2)
  c3 = r.gets(5)
  c4 = r.gets(5)
  puts "pipe_utf8_lim=#{c1.inspect}(#{c1.bytesize}),#{c2.inspect}(#{c2.bytesize}),#{c3.inspect},#{c4.inspect}"
  r.close

  # gets("\n", 5) on File and Pipe
  File.write(f_utf8, "ab\n1234567\ncd\n")
  File.open(f_utf8, "r") do |f|
    out = []
    while (l = f.gets("\n", 5))
      out << l
    end
    puts "file_sep_lim=#{out.inspect}"
  end
  r, w = IO.pipe
  w.write("ab\n1234567\ncd\n")
  w.close
  out = []
  while (l = r.gets("\n", 5, chomp: true))
    out << l
  end
  puts "pipe_sep_lim_chomp=#{out.inspect}"
  r.close

  # 8. Embedded NULs in lines & separators (File and Pipe)
  nul_data = "a\x00b\r\nc\x00d\r\n"
  File.binwrite(f_nul, nul_data)
  File.open(f_nul, "rb") do |f|
    l1 = f.gets("\r\n")
    l2 = f.gets("\r\n", chomp: true)
    puts "file_nul_crlf=#{l1.bytesize},#{l1.bytes.inspect},#{l2.bytesize},#{l2.bytes.inspect},enc=#{l1.encoding.name}"
  end
  r, w = IO.pipe
  r.binmode
  w.binmode
  w.write("hi\x00there\x00\x00tail")
  w.close
  s1 = r.gets("\x00\x00")
  s2 = r.gets("\x00\x00")
  puts "pipe_nul_sep=#{s1.bytesize},#{s1.bytes.inspect},#{s2.inspect},enc=#{s1.encoding.name}"
  r.close

  File.binwrite(f_nul, "hi\x00there\x00\x00tail")
  File.open(f_nul, "rb") do |f|
    s1 = f.gets("\x00\x00", chomp: true)
    s2 = f.gets("\x00\x00", chomp: true)
    puts "file_nul_sep_chomp=#{s1.bytesize},#{s1.bytes.inspect},#{s2.inspect}"
  end

  # 9. File.read & IO#read (empty, small, >4KB, mid-file, pipe, EISDIR)
  File.write(f_empty, "")
  e_txt = File.read(f_empty)
  e_bin = File.open(f_empty, "rb") { |f| f.read }
  puts "file_read_empty=#{e_txt.inspect},enc=#{e_txt.encoding.name},bin_enc=#{e_bin.encoding.name}"

  File.write(f_small, "hello world")
  puts "file_read_small=#{File.read(f_small).inspect}"

  big_str = ("0123456789abcdef" * 1280) + "TAIL"
  File.write(f_big, big_str)
  got_big = File.read(f_big)
  puts "file_read_big=#{got_big == big_str},size=#{got_big.bytesize}"

  # Mid-file IO#read after gets
  File.open(f_lf, "r") do |f|
    f.gets
    mid = f.read
    puts "file_read_mid=#{mid.bytesize},tail=#{mid.byteslice(-4, 4).inspect}"
  end

  # Pipe IO#read (empty, small, >4KB multi-chunk)
  r, w = IO.pipe
  w.close
  puts "pipe_read_empty=#{r.read.inspect}"
  r.close

  r, w = IO.pipe
  t = Thread.new do
    5.times { w.write("P" * 3000) }
    w.close
  end
  pbig = r.read
  t.join
  puts "pipe_read_big=#{pbig.bytesize},ok=#{pbig == 'P' * 15000}"
  r.close

  # Directory -> Errno::EISDIR
  eisdir_hit = false
  begin
    File.read(dir_path)
  rescue Errno::EISDIR
    eisdir_hit = true
  end
  puts "file_read_eisdir=#{eisdir_hit}"

  # 10. IO.select (ready read, ready write, duplicate fd in same group,
  #     same fd in rd & wr where ONLY write is ready -> rd MUST be empty!,
  #     zero timeout, short timeout, >64 fds)
  r1, w1 = IO.pipe
  r2, w2 = IO.pipe
  w1.write("a")
  res = IO.select([r1, r2], [w2], nil, 1.0)
  puts "sel_rw=#{res[0].size},#{res[0][0] == r1},#{res[1].size},#{res[1][0] == w2},#{res[2].size}"

  # Duplicate fd in same group -> both returned
  res_dup = IO.select([r1, r2, r1], nil, nil, 0)
  puts "sel_dup=#{res_dup[0].size},#{res_dup[0][0] == r1},#{res_dup[0][1] == r1}"

  # Same bidirectional fd in BOTH rd and wr where ONLY wr is ready -> rd MUST be empty!
  sock1, sock2 = Socket.pair(:UNIX, :STREAM, 0)
  res_cross = IO.select([sock1], [sock1], nil, 1.0)
  puts "sel_cross_group=rd:#{res_cross[0].size},wr:#{res_cross[1].size},wr_ok:#{res_cross[1][0] == sock1}"
  # Now write from sock2 -> BOTH rd and wr ready!
  sock2.write("hi")
  res_both = IO.select([sock1], [sock1], nil, 1.0)
  puts "sel_both=rd:#{res_both[0].size},wr:#{res_both[1].size}"
  sock1.close
  sock2.close

  # Zero timeout & short timeout when nothing ready -> nil
  puts "sel_zero_nil=#{IO.select([r2], nil, nil, 0).inspect}"
  puts "sel_short_nil=#{IO.select([r2], nil, nil, 0.02).inspect}"
  r1.close; w1.close; r2.close; w2.close

  # >64 fds (70 pipes) to test GC-allocated pollfd fallback
  many = Array.new(70) { IO.pipe }
  many_r = many.map { |p| p[0] }
  many[68][1].write("z")
  res_many = IO.select(many_r, nil, nil, 1.0)
  puts "sel_many=#{res_many[0].size},#{res_many[0][0] == many[68][0]}"
  many.each { |p| p[0].close; p[1].close }
ensure
  [f_lf, f_crlf, f_para, f_nul, f_utf8, f_empty, f_small, f_big].each do |p|
    File.delete(p) if File.exist?(p)
  end
  Dir.rmdir(dir_path) if Dir.exist?(dir_path)
end
