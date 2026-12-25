# A kept block run by instance_exec calls its self's method in the block of an iterator, beside a class whose own
# `each(&block)` hands the block to a method that only yields: that `each` keeps nothing, so the iterator's block runs
# on the self around it. (The `each` counted as one that may keep the block, and the instance_exec was refused.)
class Example
  def expect(x) = [:expect, x]
end

class Table
  def rows(sql)
    [sql, sql].each { |row| yield row }
  end
end

class Rows
  def initialize(table) = @table = table

  def each(&block)
    @table.rows("select", &block)
    self
  end
end

BLOCKS = []
def it(&block) = BLOCKS << block

it do
  wrong = [{"a" => 1}, [7], "yes"]
  wrong.each { |claim| p expect(claim) }
end
it { Rows.new(Table.new).each { |row| p expect(row) } }

BLOCKS.each { |block| Example.new.instance_exec(&block) }
