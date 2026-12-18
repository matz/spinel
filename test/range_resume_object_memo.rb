class Range; undef each; end
memo = []
e = (1..3).each_with_object(memo)
class Range; def each; yield 9; :done; end; end
p e.each { |x, m| m << x }.equal?(memo)
p memo
