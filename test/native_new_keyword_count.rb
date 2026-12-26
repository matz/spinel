# A native class's constructor counts a call's keywords as one Hash. Zlib's
# deflater takes two arguments, so `new(weight: 9)` on a value that may be its
# class is an ArgumentError there, and builds the program's class here.
require "zlib"
require "strscan"

class Vote
  attr_reader :weight
  def initialize(weight:) = @weight = weight
end

class Ballot
  attr_reader :weight, :by
  def initialize(by = "nobody", weight: 1)
    @by = by
    @weight = weight
  end
end

def pick = Vote
p pick.new(weight: 9).weight

def build(k) = k.new(weight: 3)
p build(Vote).weight, build(Ballot).weight, build(Ballot).by

def build_by(k, by) = k.new(by, weight: 4)
p build_by(Ballot, "ann").by, build_by(Ballot, "bob").weight

class Holder
  def initialize(k) = @k = k
  def votes = @k
end
def cast(holder) = holder.votes.new(weight: (print "arg "; 5)).weight
p cast(Holder.new(Vote)), cast(Holder.new(Ballot))

begin
  build(StringScanner)
rescue TypeError => e
  puts e.message
end
begin
  build_by(Vote, "ann")
rescue ArgumentError => e
  puts e.class
end

z = Zlib::Deflate.new(Zlib::BEST_SPEED)
z << "text" * 10
puts Zlib::Inflate.inflate(z.finish)
z.close
