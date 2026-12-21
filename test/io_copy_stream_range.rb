# spinel: gc-minor
require "tmpdir"
require "stringio"

def copy_range(src, dst, length, offset)
  p IO.copy_stream(src, dst, length, offset)
end

Dir.mktmpdir do |dir|
  src = File.join(dir, "source")
  dst = File.join(dir, "destination")
  bytes = "0123\0ab" * 20000
  File.binwrite(src, bytes)
  p IO.copy_stream(src, dst, 5, 2)
  p File.binread(dst).bytes
  p IO.copy_stream(src, dst, 0)
  p File.size(dst)
  File.open(src, "rb") do |input|
    input.read(3)
    File.open(dst, "wb") do |output|
      output.write("prefix")
      p IO.copy_stream(input, output, 131073, 4)
      p input.pos
      p IO.copy_stream(input, output, 3)
      p input.pos
    end
    p File.binread(dst) == "prefix" + bytes.byteslice(4, 131073) + bytes.byteslice(3, 3)
    sink = StringIO.new
    copy_range(input, sink, nil, bytes.bytesize - 3)
    copy_range(src, sink, 4, bytes.bytesize + 1)
    copy_range(StringIO.new("test"), sink, 2, nil)
    p sink.string.bytes
    p input.pos
    copy_range(input, dst, 2, nil)
    p File.binread(dst).bytes
    p input.pos
  end
  begin
    p IO.copy_stream(StringIO.new("abc"), dst, 2, 1)
  rescue ArgumentError => e
    puts e.message
  end
end

# the destination is written where it stands, whatever read it before
require "tmpdir"
require "stringio"

def move(g, k)
  case k
  when 1 then g.rewind
  when 2 then g.seek(4)
  when 3 then g.seek(2, IO::SEEK_CUR)
  when 4 then g.seek(-3, IO::SEEK_END)
  when 5 then g.write("34")
             g.rewind
  when 6 then g.read(2)
  when 7 then g.gets("e")
  when 8 then g.getc
  when 9 then g.readpartial(3)
  when 10 then g.sysread(3)
  when 11 then g.pread(2, 1)
  when 12 then g.ungetc("Z")
  end
end

Dir.mktmpdir do |dir|
  path = File.join(dir, "dst")
  src = File.join(dir, "src")
  File.binwrite(src, "qrstuvwxyz")
  states = [[1, 9], [1, 10], [2, 9], [2, 10], [3, 9], [4, 10], [5, 9], [1, 11], [2, 11],
            [6, 0], [7, 0], [8, 0], [1, 6], [2, 7], [3, 8], [8, 12], [9, 0], [10, 0], [12, 0], [12, 9]]
  ["r+", "w+", "r+b"].each do |mode|
    states.each do |a, b|
      3.times do |form|
        File.binwrite(path, "abcdefghij")
        File.open(path, mode) do |g|
          if mode == "w+"
            g.write("abcdefghij")
            g.rewind
          end
          move(g, a)
          move(g, b)
          case form
          when 0 then IO.copy_stream(StringIO.new("KLMNOP"), g, 3)
          when 1 then File.open(src, "rb") { |f| IO.copy_stream(f, g, 3, 2) }
          else
            IO.copy_stream(StringIO.new("KLM"), g, 2)
            IO.copy_stream(StringIO.new("NOP"), g, 2)
          end
          p g.pos
          g.write("#")
        end
        p File.binread(path)
      end
    end
  end
end

# the source is read from where it stands, whatever read it before
def read_on(g, k)
  case k
  when 0 then g.pos
  when 1 then g.read(4)
  when 2 then g.gets
  else g.readpartial(3)
  end
end

Dir.mktmpdir do |dir|
  path = File.join(dir, "src")
  data = "ab\ncdefg\nhijklmn\nopqrstuvwxyz\n"
  states = [[0, 0], [1, 9], [2, 9], [3, 9], [4, 10], [6, 0], [7, 0], [8, 0], [1, 6], [2, 7],
            [8, 12], [9, 0], [10, 0], [12, 0], [12, 9], [9, 12]]
  ["r", "rb", "r+"].each do |mode|
    states.each do |a, b|
      4.times do |k|
        [3, 1].each do |length|
          File.binwrite(path, data)
          File.open(path, mode) do |g|
            move(g, a) unless a == 5
            move(g, b) unless b == 5
            o = StringIO.new
            IO.copy_stream(g, o, length)
            p [o.string, read_on(g, k)]
          rescue EOFError
            p :eof
          end
        end
      end
    end
  end
  # another handle on the descriptor reads what follows the copy
  File.open(path, "rb") do |g|
    g.seek(4)
    IO.copy_stream(g, StringIO.new, 3)
    p IO.for_fd(g.fileno, autoclose: false).sysread(3)
  end
end

# a path destination is emptied before the offset of a non-IO source is refused
Dir.mktmpdir do |dir|
  path = File.join(dir, "dst")
  File.binwrite(path, "abc")
  begin
    IO.copy_stream(StringIO.new("xyz"), path, 1, 1)
  rescue ArgumentError => e
    p e.message
  end
  p File.size(path)
end
