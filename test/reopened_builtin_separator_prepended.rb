# File's own Separator comes ahead of one in a module that File prepends
module Parts
  Separator = "part"
end
class File
  prepend Parts
  def self.part = Separator
end
p File::Separator, File.const_get(:Separator), File.const_get(:Separator, false), File.part
p File.const_defined?(:Separator, false), Parts::Separator
