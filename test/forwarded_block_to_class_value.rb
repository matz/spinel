# A method that hands its block on (`def size(*args, &block) = held.size(*args, &block)`), defined where the run
# may come past it, written out at the calls: the block is read as a value where the receiver may be a class.
module Token
  def respond_to_missing?(name, include_private = false) = false
end
class Other
  def size(*a) = yield(a.size)
end
class Sub
  attr_accessor :expressions
  def initialize(e) = @expressions = e
  if ARGV.empty?
    def size(*args, &block)
      expressions.size(*args, &block)
    end
  end
end
class Seq < Sub; end
def pick(name) = Object.const_get(name)
x = [Sub.new([1, 2]), Seq.new({ 1 => 3 }), Seq.new(Sub.new([5])), Seq.new(pick("File")), Sub.new(Other.new)]
x.first(3).each { |e| p e.size }
blk = proc { |z| p z }
p x[0].size(&blk), x[1].size(&blk)
p x[3].size("/dev/null"), x[3].size("/dev/null", &blk)
p x[4].size(7, &blk), x[4].size(1, 2) { |z| z + 1 }

class OtherList
  def [](*a) = yield(a.size)
end
class List
  attr_accessor :expressions
  def initialize(e) = @expressions = e
  if ARGV.empty?
    def [](*args, &block)
      expressions.[](*args, &block)
    end
  end
end
class SubList < List; end
y = [List.new([1, 2]), SubList.new({ 1 => 3 }), SubList.new(List.new([5])), SubList.new(pick("Dir")), List.new(OtherList.new)]
y.first(3).each { |e| p e[0] }
p y[0].[](1, &blk), y[1].[](1, &blk)
p y[3]["*.zork"], y[3].[]("*.zork", &blk)
p y[4].[](7, &blk), y[4].[](1, 2) { |z| z + 1 }
