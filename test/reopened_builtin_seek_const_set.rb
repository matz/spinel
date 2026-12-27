# IO's SEEK_DATA set in its body by const_set and SEEK_HOLE under a condition, read on File; File keeps its Separator
class IO
  const_set(:SEEK_DATA, 77)
  SEEK_HOLE = 78 if ARGV.empty?
  Separator = :io
end
class File
  def self.hole = SEEK_HOLE
end
def data = File::SEEK_DATA
p File::SEEK_DATA, data, IO::SEEK_DATA
p File::SEEK_HOLE, File.hole, IO::SEEK_HOLE
p File::Separator, IO::Separator
