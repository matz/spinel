class Cnt
  include Enumerable
  def each; yield 1; puts "after1"; yield 2; end
end
[Cnt.new, [1, 2]].each { |o| p o.first }
