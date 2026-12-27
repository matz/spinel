# IO keeps its own SEEK_DATA beside one a module brings into File, and File its Separator beside one written into IO
module Brought
  SEEK_DATA = 99
end
File.include Brought
Separator = :top
class IO
  Separator = :io
end
p IO.const_get(:SEEK_DATA, false) == IO::SEEK_DATA, IO.const_get(:SEEK_DATA) == IO::SEEK_DATA, File.const_get(:SEEK_DATA)
p File.const_get(:Separator, false), File.const_get(:Separator), File::Separator
p IO.const_get(:Separator, false), IO::Separator
