# IO's own SEEK_DATA comes ahead of one in a module that IO prepends, which File finds ahead of IO's
module Seeks
  SEEK_DATA = 99
end
class IO
  prepend Seeks
  def self.data = SEEK_DATA
end
p IO::SEEK_DATA == 99, IO.const_get(:SEEK_DATA) == 99, IO.const_get(:SEEK_DATA, false) == 99, IO.data == 99
p IO.data == IO::SEEK_DATA, defined?(IO::SEEK_DATA), File::SEEK_DATA, File.const_get(:SEEK_DATA)
