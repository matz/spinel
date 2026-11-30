# IO includes File::Constants: IO.const_get and IO.const_defined? see its
# names, and IO's own event masks READABLE, PRIORITY and WRITABLE resolve.
p IO.const_get(:RDONLY) == File::RDONLY
p IO.const_get(:LOCK_EX) == File::LOCK_EX
p IO.const_get(:FNM_CASEFOLD)
p IO.const_defined?(:RDONLY)
p IO.const_defined?(:RDONLY, false)
p IO.const_defined?(:SEEK_SET, false)
p IO.const_defined?(:SEPARATOR)
p [IO::READABLE, IO::PRIORITY, IO::WRITABLE]
p [File::READABLE, File::WRITABLE]
p IO.const_get(:WRITABLE)
p IO.const_defined?(:READABLE, false)
p File.const_defined?(:RDONLY, false)
# nil as the second argument is the own-only lookup, as false is
p IO.const_defined?(:RDONLY, nil)
p File.const_defined?(:RDONLY, nil)
# const_get with nil is the own-only lookup: File::Constants' names are IO's
# through an include
begin
  IO.const_get(:RDONLY, nil)
rescue NameError => e
  puts e.message
end
p IO.const_get(:SEEK_SET, nil)
p IO.const_get(:READABLE, nil)
p File.const_get(:SEPARATOR, nil)
begin
  File.const_get(:RDONLY, nil)
rescue NameError => e
  puts e.message
end
# the false form finds IO's own SEEK_* and event masks and File's own
# separators, and rejects a File::Constants name on IO and File
p IO.const_get(:READABLE, false), IO.const_get(:PRIORITY, false), IO.const_get(:WRITABLE, false)
p IO.const_get(:SEEK_SET, false), File.const_get(:SEPARATOR, false)
begin
  IO.const_get(:RDONLY, false)
rescue NameError => e
  puts e.message
end
begin
  File.const_get(:RDONLY, false)
rescue NameError => e
  puts e.message
end
begin
  File.const_get(:SEEK_SET, false)
rescue NameError => e
  puts e.message
end
