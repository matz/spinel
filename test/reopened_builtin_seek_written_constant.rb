# a SEEK_DATA or SEEK_HOLE written into IO is the one a read on File, or in its body, finds
class IO
  SEEK_DATA = 77
  def self.data = SEEK_DATA
end
IO::SEEK_HOLE = 78
class File
  def self.data = SEEK_DATA
  def self.hole = SEEK_HOLE
end
def seeks = [File::SEEK_DATA, File::SEEK_HOLE, IO::SEEK_DATA, IO::SEEK_HOLE]
p File::SEEK_DATA, File::SEEK_HOLE, IO::SEEK_DATA, IO::SEEK_HOLE
p seeks, File.data, File.hole, IO.data
p File.const_get(:SEEK_DATA), IO.const_get(:SEEK_DATA), IO.const_get(:SEEK_DATA, false)
p defined?(File::SEEK_DATA), defined?(IO::SEEK_HOLE)
