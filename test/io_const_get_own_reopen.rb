# A File::Constants name the program defines on IO or File itself is the
# receiver's own: const_get with nil or false and const_defined? find it
class IO
  RDONLY = 7
end
class File
  TRUNC = 99
end
p IO.const_get(:RDONLY, nil), IO.const_get(:RDONLY, false), IO.const_get(:RDONLY), IO::RDONLY
p IO.const_defined?(:RDONLY, false), IO.const_defined?(:RDONLY, nil)
p File.const_get(:TRUNC, nil), File.const_get(:TRUNC, false), File.const_defined?(:TRUNC, false)
begin
  IO.const_get(:WRONLY, nil)
rescue NameError => e
  puts e.message
end
# The top-level reopen is the builtin IO: IO's own names stay its own
p IO.const_get(:READABLE, false), IO.const_get(:READABLE, nil), ::IO.const_get(:SEEK_SET, false)
p File.const_get(:SEPARATOR, false), File.const_get(:SEPARATOR, nil)
# A program class under a module with the leaf IO or File is its own class:
# a name it inherits from its superclass is a NameError for the own-only lookup
class Parent
  READABLE = 7
  SEEK_SET = 9
  SEPARATOR = "x"
end
module App
  class IO < Parent
    PRIORITY = 5
  end
  class File < Parent; end
  def self.inside
    IO.const_get(:READABLE, false)
  rescue NameError => e
    e.class
  end
end
def own_only
  yield
rescue NameError => e
  e.class
end
p own_only { App::IO.const_get(:READABLE, false) }
p own_only { App::IO.const_get(:READABLE, nil) }
p own_only { App::IO.const_get(:SEEK_SET, false) }
p own_only { App::File.const_get(:SEPARATOR, false) }
p own_only { App::File.const_get(:SEPARATOR, nil) }
p App.inside
p App::IO.const_get(:READABLE), App::File.const_get(:SEPARATOR)
p App::IO.const_get(:PRIORITY, false), App::IO.const_get(:PRIORITY, nil)
# and the builtin's File::Constants names, event masks and separators are
# the builtin's alone: App::IO::WRONLY is a NameError
def name_error
  yield
rescue NameError => e
  e.message
end
puts name_error { App::IO::WRONLY }
puts name_error { App::IO::WRITABLE }
puts name_error { App::IO::SEEK_END }
puts name_error { App::IO.const_get(:WRONLY) }
puts name_error { App::File::PATH_SEPARATOR }
puts name_error { App::File::APPEND }
puts name_error { App::File.const_get(:PATH_SEPARATOR) }
module App
  def self.flag
    IO::WRONLY
  rescue NameError => e
    e.class
  end
end
p App.flag
p IO::WRONLY, ::IO::WRITABLE, File::SEPARATOR, File.const_get(:APPEND) == IO::APPEND
# a qualified name with nil is looked up segment by segment
module Outer
  module Inner
    DEEP = 7
  end
end
p Outer.const_get("Inner::DEEP", nil), Outer.const_get("Inner::DEEP")
