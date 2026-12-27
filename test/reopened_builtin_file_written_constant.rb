# a Separator or SEEK_DATA written into File is File's, whatever IO or the top level has
Separator = :top
class File
  Separator = :file
  SEEK_DATA = 77
  def self.both = [Separator, SEEK_DATA]
end
def paths = [File::Separator, File::SEEK_DATA]
p paths, File.both
p File.const_get(:Separator), File.const_get(:SEEK_DATA, false), File::SEPARATOR
p defined?(File::Separator), defined?(File::SEEK_DATA)
