# A module included at the top level brings its constants after Object's own:
# ARGV, STDOUT, String and the like still mean Object's there, in a method,
# a class and a block.
module M
  ARGV = 19
  ENV = { "a" => 1 }
  STDOUT = :out
  RUBY_VERSION = 3
  String = 5
  Time = "t"
  OWN = "mine"
  def self.all = [ARGV, ENV, STDOUT, RUBY_VERSION, String, Time, OWN]
end
include M

module N
  ARGV = 7
end

def size(list = ARGV) = list.size
class K
  def read = [ARGV.size, ENV.key?("a"), OWN]
end
class Uses
  include N
  def read = [ARGV, STDOUT.class, OWN]
end
module Other
  def self.read = [ARGV.length, OWN]
end

p ARGV.length, ENV.key?("a"), RUBY_VERSION.class, String.new("s"), Time.now.class
STDOUT.puts "to stdout"
p OWN, size, K.new.read, Uses.new.read, Other.read
p [1].map { |x| x + ARGV.size }
p M.all, M::ARGV, M::String, ::ARGV.size
