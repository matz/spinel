require "tmpdir"
# A test of an open File asks its descriptor: the path may be another file's by now, or gone
def show(f)
  p [File.exist?(f), File.file?(f), File.directory?(f), File.size(f), File.size?(f), File.zero?(f), File.empty?(f)]
  p [File.chardev?(f), File.pipe?(f), File.socket?(f), File.blockdev?(f), File.mtime(f).class, File.mtime(f) == f.mtime]
end
Dir.mktmpdir do |dir|
  n = File.join(dir, "x.txt")
  File.write(n, "abc")
  f = [File.open(n), 5][ARGV.size]
  show(f)
  File.rename(n, n + "2")
  show(f)
  File.write(n, "longer text")
  show(f)
  File.delete(n)
  File.delete(n + "2")
  show(f)
  p File.basename(f), File.extname(f), File.readable?(f)
  f.close
  %i[exist? file? directory? size size? zero? mtime].each do |m|
    r = begin
      case m
      when :exist? then File.exist?(f)
      when :file? then File.file?(f)
      when :directory? then File.directory?(f)
      when :size then File.size(f)
      when :size? then File.size?(f)
      when :zero? then File.zero?(f)
      else File.mtime(f)
      end
    rescue IOError => e
      e.message
    end
    p [m, r]
  end
  r, w = IO.pipe
  q = [r, 5][ARGV.size]
  p File.exist?(q), File.file?(q), File.size(q)
  w.close
  o = [$stdin, 5][ARGV.size]
  p File.exist?(o)
end
