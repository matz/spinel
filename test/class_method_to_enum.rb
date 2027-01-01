# to_enum in a class method: in `class << self`, with no method name, and with a size block.
class Registry
  class << self
    include Enumerable
    def add(x) = (@all ||= []).push(x).then { self }
    def each
      return to_enum { @all.size } unless block_given?
      @all.each { |x| yield x }
      self
    end
    def twice
      return enum_for(:twice) unless block_given?
      @all.each { |x| yield x; yield x }
    end
    def upto(n)
      return to_enum(__method__, n) { n } unless block_given?
      n.times { |i| yield i }
    end
    def hidden = secret.to_a
    private def secret
      return to_enum(:secret) { 7 } unless block_given?
      yield 3
    end
  end
end
class Sub < Registry; end
Registry.add(3).add(1)
Sub.add(9)
p Registry.sort, Registry.each.size, Registry.each.to_a, Registry.each.next, Registry.each.with_index(1).to_a
p Sub.each.size, Sub.each.to_a, Registry.each.inspect, Registry.each { }.equal?(Registry)
p Registry.twice.to_a, Registry.twice.size, Registry.upto(2).size, Registry.upto(2).to_a, Registry.hidden
e = Registry.each
Registry.add(6)
p e.size, e.to_a

class Table
  @n = 4
  def self.each
    return to_enum unless block_given?
    yield 9
  end
  def self.rows(k, by: 1)
    return to_enum(:rows, k, by: by) { @n * k * by } unless block_given?
    k.times { |i| yield i * by }
  end
  def self.many(*a)
    return enum_for(__method__, *a) { a.size } unless block_given?
    a.each { |x| yield x }
  end
  def self.pick(x)
    unless block_given?
      return to_enum(:pick, x) do
        next 0 if x.nil?
        x.size
      end
    end
    x&.each { |v| yield v }
  end
end
p Table.each.to_a, Table.each.size, Table.rows(2, by: 3).size, Table.rows(2, by: 3).to_a
p Table.many(1, 2, 3).size, Table.many(1, 2).to_a, Table.pick(nil).size, Table.pick([7, 8]).size, Table.pick([7]).to_a

module Steps
  module_function
  def walk(n)
    return to_enum(:walk, n) { n * 2 } unless block_given?
    n.times { |i| yield i; yield(-i) }
  end
end
p Steps.walk(2).to_a, Steps.walk(2).size
