# spinel: rbs-seed-check
# A constant that holds an object is no Struct: `INDEX_STORE[:add]` calls the
# object's own `[]` and gives no Struct's member the Symbol. Read as one,
# `run.to_proc` below sent any name, and IndexTotal#add's declared Integer was
# widened by a call the program does not make.
class IndexStore
  def [](name) = "table #{name}"
end

class IndexTotal
  attr_reader :sum
  def initialize(sum) = @sum = sum
  def add(count) = IndexTotal.new(@sum + count)
end

IndexStep = Struct.new(:run)
INDEX_STORE = IndexStore.new
puts INDEX_STORE[:add]

def twice(step)
  run = step.run
  run ? run.to_proc.call(21) : "none"
end

puts twice(IndexStep.new(proc { |n| n * 2 }))
puts twice(IndexStep.new(nil))
puts IndexTotal.new(1).add(2).sum
