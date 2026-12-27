# A module mixed into a class of a namespace that shares its last name with a builtin, into another builtin, or after
# the read has run, leaves the builtin's constant as it is.
module Locks
  LOCK_EX = "nested"
end
module Shares
  LOCK_SH = "called"
end
module Outer
  class File
    include Locks
  end
end
Outer::File.include(Shares)
module Again
  class File
  end
end
module Again
  File.include(Locks)
end
class File
  def self.locks = [LOCK_EX, LOCK_SH]
end
p File.locks, Outer::File::LOCK_EX, Again::File::LOCK_EX

module Seps
  Separator = "custom"
end
String.include(Seps)
class File
  def self.sep = Separator
end
p File::Separator, File.sep, File.const_get(:Separator, false), File.const_defined?(:Separator, false)
p String::Separator

module Late
  LOCK_NB = "late"
end
class File
  def self.nb = LOCK_NB
end
p File.nb == 4
File.include(Late)
class File
  def self.nb2 = LOCK_NB
end
p File.nb2

# a module that a class of the program includes too
module Both
  LOCK_UN = "both"
end
class Plain
  include Both
end
class File
  include Both
  def self.un = LOCK_UN
end
p File.un, Plain::LOCK_UN

# const_get finds File's Separator ahead of a top-level one
Separator = 70
p File.const_get(:Separator, false), File.const_get(:Separator), IO.const_get(:Separator)
