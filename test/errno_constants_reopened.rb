# A program's `module Errno` adds its constants after CRuby's errno names,
# once each (ENOENT is one of them), and its own `def self.const_get`
# answers Errno.const_get. A listed name the program writes is its value
# (ECHRNG and EBADE are Errno::NOERROR on macOS and classes on Linux).
module Errno
  EXTRA = 1
  ENOENT = 123
  ECHRNG = 124
  def self.const_get(name, *) = [:mine, name]
end
names = Errno.constants
p names.size
p names.include?(:EXTRA)
p names.include?(:ENOENT)
p names.count(:ENOENT)
p Errno.const_defined?(:EXTRA)
p Errno.const_get(:EACCES)
p Errno::EACCES
::Errno::EBADE = 125
p Errno::ECHRNG
p Errno::EBADE
begin
  begin
    raise Errno::EACCES
  rescue Errno::ECHRNG
    p :wrong
  end
rescue TypeError => e
  p e.message
end
# a top-level Errno::X write is the program's value, and NOERROR stays the
# class (EL3HLT is written nowhere else; Errno::NOERROR on macOS)
Errno::EL3HLT = 128
p Errno::EL3HLT
p Errno::NOERROR
