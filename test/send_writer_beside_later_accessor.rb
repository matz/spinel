# spinel: share
# x.send(:level=, v) answers what the method returns, nil here, where another
# class's later attr_accessor makes a writer of the name that answers v.
class Tag
  attr_reader :name
  def initialize(name) = @name = name
end

class Quiet
  def level=(v)
    puts "level #{v}"
  end
  def ratio=(v)
    puts "ratio #{v}"
  end
  def tag=(v)
    puts "tag #{v.name}"
  end
  def items=(v)
    puts "items #{v.inspect}"
  end
  def err=(v)
    puts "err #{v.message}"
  end
end
class Report; end

TAG = Tag.new("t")
ITEMS = [1, "x"]
ERR = StandardError.new("e")

def level(x) = x.send(:level=, 3)
def ratio(x) = x.public_send(:ratio=, 2.5)
def tag(x) = x.send(:tag=, TAG)
def items(x) = x.public_send(:items=, ITEMS)
def err(x) = x.send(:err=, ERR)
def all(x) = [level(x), ratio(x), tag(x), items(x), err(x)]
puts all(Quiet.new).inspect
begin
  all(Report.new)
rescue NoMethodError => e
  puts e.message
end

class Report
  attr_accessor :level, :ratio, :tag, :items, :err
end
report = Report.new
p all(report).map { |v| v.class }, all(Quiet.new)
p report.level, report.ratio, report.tag.equal?(TAG), report.items.equal?(ITEMS), report.err.equal?(ERR)
