# The writers of GzipWriter and GzipReader give their argument, as CRuby's do,
# when they are called with send or through a Method, not what they stored.
# spinel: share
require "zlib"
require "stringio"

# Has the same writers, so a call on either class finds its method at run time.
class Settings
  def sync=(v); @sync = v; end
  def mtime=(v); @mtime = v; end
  def orig_name=(v); @orig_name = v; end
  def comment=(v); @comment = v; end
end

def sync(x, v) = [x.send(:sync=, v), x.method(:sync=).call(v)]
def mtime(x, v) = [x.send(:mtime=, v), x.method(:mtime=).call(v)]
def orig_name(x, v) = [x.send(:orig_name=, v), x.method(:orig_name=).call(v)]
def comment(x, v) = [x.send(:comment=, v), x.method(:comment=).call(v)]

gz = Zlib::GzipWriter.new(StringIO.new(+""))
reader = Zlib::GzipReader.new(StringIO.new(Zlib.gzip("text")))
name = "a\0b"
p gz.send(:sync=, 1), reader.send(:sync=, 1), gz.send(:mtime=, 7.5)
p gz.send(:orig_name=, name), gz.send(:comment=, name)
p gz.method(:sync=).call(1), reader.method(:sync=).call(1), gz.method(:mtime=).call(7.5)
p gz.method(:orig_name=).call(name), gz.method(:comment=).call(name)

p sync(Settings.new, 1), sync(gz, 1), sync(reader, 1), gz.sync, reader.sync
p mtime(Settings.new, 7.5), mtime(gz, 7.5), gz.mtime.to_i
p orig_name(Settings.new, name), orig_name(gz, name), gz.orig_name
p comment(Settings.new, name), comment(gz, name), gz.comment
# the String that was given, not a copy
p [orig_name(gz, name), comment(gz, name)].flatten.all? { |s| s.equal?(name) }
