# to_enum on a class or module: not directly returned from its class method, or called on its name.
class List
  ITEMS = [1, 2]
  def self.each = block_given? ? ITEMS.each { |x| yield x } : to_enum
  def self.at(i, k)
    e = enum_for(:at, i + 1, k) { i * 10 }
    return e unless block_given?
    yield i
    yield k
  end
  def self.pairs = enum_for(:each).each_slice(2).to_a
  class << self
    def twice
      if block_given?
        yield 1
        yield 1
      else
        to_enum(__method__) { 2 }
      end
    end
    def firsts(n) = to_enum(:each).first(n)
    private def hid = yield(8)
    def shown = to_enum(:hid).to_a
  end
end
class Sub < List; end
p List.each.to_a, List.each.inspect, List.each.next, List.each.with_index.to_a, Sub.each.to_a
p List.at(1, 2).to_a, List.at(3, 2).size, List.pairs, List.twice.to_a, List.twice.size, List.firsts(1), List.shown

# from outside; the arguments are read at the call
x = 5
e = List.to_enum(:at, x, 6)
x = 7
p e.to_a, e.size, List.to_enum.to_a, List.to_enum(:each) { 9 }.size, List.enum_for(:twice).with_index.to_a
p List::ITEMS.to_enum.to_a

module Tool
  extend self
  def go
    return to_enum(:go) { 1 } unless block_given?
    yield 5
  end
end
p Tool.go.to_a, Tool.go.size, Tool.to_enum(:go).next
class User
  include Tool
end
p User.new.go.to_a
