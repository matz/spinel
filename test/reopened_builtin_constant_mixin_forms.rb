# A bare constant in a reopened File, where a module of the program with a constant of that name is mixed in under a
# condition, by send, from a nested module of the same last name, or into IO above File.
RDONLY = 9
CREAT = 9
SEEK_END = 9
TRUNC = 9
module Sent
  EXCL = 1000
end
File.send(:include, Sent)
module Outer
  module Twin
    OTHER = 7
  end
end
module Twin
  RDONLY = 1000
end
module Maybe
  CREAT = 1000
end
module Above
  SEEK_END = 1000
end
module One
  TRUNC = 1
end
module Two
  TRUNC = 2
end
class IO
  prepend Above
end
class File
  include Outer::Twin
  include Maybe unless ARGV.empty?
  include One, Two
  def self.sent(x)
    case x
    in 1 then EXCL
    else 5
    end
  end
  def self.twin = RDONLY
  def self.maybe = [CREAT] == [File::CREAT]
  def self.above = [SEEK_END]
  def self.first(x)
    case x
    in TRUNC then TRUNC
    else 0
    end
  end
end
p File.sent(1), File.twin, File.maybe, File.above, File.first(1), File.first(2)

# a block that reads a constant defined nowhere, where another block of the same method gives an Integer
def shown
  p yield
rescue NameError => e
  puts e.message
end
def added
  p yield + 1
rescue NameError => e
  puts e.message
end
shown { File.twin }
shown { File::NOWHERE }
added { File.twin }
added { File::NOWHERE }
