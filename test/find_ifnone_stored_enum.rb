# find(ifnone) and detect(ifnone) leave the Enumerator that a blockless each
# answered as it was.
G = [1, 2, 3].each
$g = [1, 2, 3].each
S = Enumerator.new { |y| y << 1; y << 2; y << 3 }

class Array
  def each(&b) = b ? (yield 1; self) : G
end

class Hash
  def each
    return $g unless block_given?
    yield [1, 2]
    self
  end
end

class H
  include Enumerable
  def each = block_given? ? yield(1) : mine
  def mine = @e ||= [1, 2].each
end

fp = -> { :miss }
p G.size
p [9].find(fp).size
p G.size

p({ a: 1 }.detect(fp).size)
p $g.size

m = [H.new, [1]][ARGV.size]
p m.mine.size
p m.find(fp).size
p m.mine.size

# one stepped with next before find keeps its place
class J
  include Enumerable
  def each = block_given? ? yield(1) : S
end
p S.next
p J.new.find(fp).size
p S.next
