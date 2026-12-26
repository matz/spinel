# a write after a buffered read goes to the position of the file, whichever method writes
require "tmpdir"
path = File.join(Dir.tmpdir, "wr_probe_#{Process.pid}")
ops = {
  write: ->(f) { f.write("tail") }, print: ->(f) { f.print("tail") }, puts: ->(f) { f.puts("tail") },
  shovel: ->(f) { f << "tail" }, printf: ->(f) { f.printf("%s", "tail") }, putc: ->(f) { f.putc("T") },
  syswrite: ->(f) { f.syswrite("tail") }, write2: ->(f) { f.write("ta", "il") },
}
reads = { gets: ->(f) { f.gets("9") }, getc: ->(f) { f.getc }, read: ->(f) { f.read(12) }, line: ->(f) { f.each_line("9") { break } }, byte: ->(f) { f.getbyte }, unget: ->(f) { f.getc; f.ungetc("0") }, eof: ->(f) { f.eof? }, none: ->(f) { } }
reads.each do |rn, r|
  ops.each do |on, o|
    out = %w[r+ a+ w+].map do |mode|
      File.binwrite(path, "0123456789" * 1000)
      f = File.open(path, mode)
      if mode == "w+"
        f.write("0123456789" * 1000)
        f.rewind
      end
      r.(f)
      begin
        o.(f)
        x = [f.pos, f.read(3)]
      rescue IOError => e
        x = [e.message]
      end
      f.close
      s = File.binread(path)
      [*x, s.index(/t|T/), s.size]
    end
    puts "#{rn} #{on}: #{out.inspect}"
  end
end
# with bytes put back
moves = {
  long: ->(f) { f.gets; f.rewind; f.ungetc("XYZ") }, at0: ->(f) { f.ungetc("Q") }, two: ->(f) { f.read(4); f.ungetc("PQ") },
  over: ->(f) { f.getc; f.ungetc("ABCD") }, end: ->(f) { f.read; f.ungetc("Z") }, byte: ->(f) { f.getbyte; f.ungetbyte(65) },
  endall: ->(f) { f.read; f.eof? }, seek: ->(f) { f.read(3); f.seek(6); f.ungetc("K") }, part: ->(f) { f.read(4); f.ungetc("PQR"); f.getc },
}
moves.each do |n, m|
  out = %w[r+ w+ a+].map do |mode|
    File.binwrite(path, "abcdefghij")
    f = File.open(path, mode)
    (f.write("abcdefghij"); f.rewind) if mode == "w+"
    m.(f)
    f.write("#")
    pos = f.pos
    f.close
    [pos, File.binread(path)]
  end
  puts "#{n}: #{out.inspect}"
end
File.delete(path)
