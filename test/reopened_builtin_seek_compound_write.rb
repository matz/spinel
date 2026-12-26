# a `&&=` into IO or File writes the program's constant, which the reads find
SEEK_DATA = 4
SEEK_HOLE = 4
IO::SEEK_DATA &&= 5
File::SEEK_HOLE &&= 6
class IO
  def self.data = SEEK_DATA
end
class File
  def self.data = SEEK_DATA
  def self.hole = SEEK_HOLE
end
p IO.data, File.data, File.hole
p IO.const_get(:SEEK_DATA), File.const_get(:SEEK_DATA), File.const_get(:SEEK_HOLE)
