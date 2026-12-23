# The Enumerator of a blockless find(ifnone) or detect(ifnone) has no size.
fp = -> { :miss }
a = [1, 2, 3, 4]
p a.find(fp).size
p a.detect(fp).size
p((1..5).find(fp).size)
p({ a: 1 }.find(fp).size)
p %w[a b].find(fp).size
m = [[1, 2], :x][0]
p m.find(fp).size

class E
  include Enumerable
  def each
    yield 1
    yield 2
  end
end
p E.new.find(fp).size

e = a.find(fp)
p e.size
p e.to_a
p e.next
p a.find(fp).each { |x| x > 9 }
p a.find(fp).each { |x| x > 2 }
p a.find(fp).with_index.size
p a.find.size
