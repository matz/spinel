# super in a Hash or Array subclass's own `self.[]` is Hash[] or Array[]: it
# makes an instance of the class the call is made on, without its initialize.
class Table < Hash
  attr_accessor :given
  def initialize(*)
    puts "initialize"
    super
  end
  def replace(other) = raise("not called")
  def self.[](*args) = super.tap { |t| t.given = args.size }
end
class SubTable < Table
  def self.[](*args) = super.merge!(sub: true)
end

t = Table[1, 2]
p t, t.class, t.given
p Table[], Table[[[1, 2], [3, 4]]], Table[{ a: 1 }].class
p SubTable[1, 2], SubTable[1, 2].class
p [Table][0][5, 6], Table.send(:[], 7, 8)
[[1], [1, 2, 3], [nil]].each do |args|
  Table[*args]
rescue ArgumentError => e
  puts e.message
end

# the arguments are copied, and a default is not taken over
from = Hash.new(5)
from[1] = 2
t = Table[from]
t[3] = 4
p from, t, t[9]

class Keyed < Hash
  def self.[](hash = {}) = super(hash.transform_keys(&:to_s))
end
p Keyed[], Keyed[{ a: 1 }], Keyed[{ a: 1 }].class

class List < Array
  def self.[](*items)
    return :none if items.empty?
    items = items.map { |i| i * 2 } if items.size > 1
    super
  end
end
class SubList < List; end
p List[], List[1], List[1, 2], SubList[1, 2].class

class Texts < Array
  class << self
    def [](*items) = super(*items.map(&:to_s))
    alias of []
  end
end
p Texts[1, :b], Texts.of(2), Texts.of(2).class

# the same module's super, in a Hash, an Array and a class with its own
module More
  def [](*args) = super(*args, 7, 8)
end
class MoreTable < Hash; extend More; end
class MoreList < Array; extend More; end
class Own
  def self.[](*args) = [:own, args]
end
class MoreOwn < Own; extend More; end
p MoreTable[1, 2], MoreList[1], MoreOwn[3]
