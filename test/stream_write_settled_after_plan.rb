# A class whose write is made before any instance of it, in a program that
# also stores an object in $stderr: the write is the only one its objects
# ever have, however the calls around it are rewritten.
require 'forwardable'

def self.width
  Line.ambiguous_width
end
3.times do |i|
  if i > 5
    0
  else
    p i if i > 1
    width if i > 6
  end
end
def run_for_operators(name, *args)
  __send__(name, *args)
end

class Dumb
  def write(string)
    STDOUT.write("[#{string}]")
    string.size
  end
end

class Core
  def ambiguous_width = 2
end

module Line
  extend SingleForwardable
  READER = method(:attr_reader)
  def self.core = (@core ||= Core.new)
  $stderr = Dumb.new if ARGV.size > 3
  def_single_delegators :core, :ambiguous_width
end

HISTORY = []
p width
p Line::READER.name
run_for_operators(:puts, 5)
gate = Dumb.new
HISTORY << 0
p gate.write('a')
STDOUT.flush
$stderr = gate
warn 'b'
$stdout = gate
print 'c'
puts 'd'
$stdout = STDOUT
$stderr = STDERR
p HISTORY
