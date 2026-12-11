# A Marshal.load of a stream the program does not show (read back from a
# file) may make an object of any class, listing its ivars in the stream's
# order, which is not the order initialize assigns them in.
require "tmpdir"

class FileLoaded
  def fill = (@second = 5; @first = 6)
  def initialize = (@first = 1; @second = 2)
  attr_reader :first, :second
end

# o:\x0fFileLoaded with @second first, then @first (written by CRuby from an
# allocated object that filled in that order)
path = File.join(Dir.tmpdir, "spinel_ivar_order_marshal_load_file_#{Process.pid}.bin")
File.binwrite(path, "\x04\bo:\x0fFileLoaded\a:\f@secondi\n:\v@firsti\v")
loaded = Marshal.load(File.binread(path))
File.delete(path)
p loaded.instance_variables
p [loaded.first, loaded.second]
loaded.fill
p loaded.instance_variables
p FileLoaded.new.instance_variables
