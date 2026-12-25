# A class macro whose calls are all expanded was refused for its own body's
# define_method when a stored block called a method of the same name on its
# parameter: nothing is known of that receiver, so the call listed the macro
# beside the table's method, and that counted as a call of it.
class Model
  def self.column(name, type, null: true)
    define_method(name) { @v }
  end
  def initialize(v) = @v = v
end
class Item < Model
  column :id, :integer
end
class Table
  attr_reader :cols
  def initialize = @cols = []
  def column(name, type, null: true) = @cols << [name, type, null]
end
class Schema
  def create_table(name)
    t = Table.new
    yield t
    p [name, t.cols]
  end
end
BLOCKS = []
def keep(&block) = BLOCKS << block
p Item.new(3).id
keep { |schema| schema.create_table(:t) { |t| t.column :data, :blob, null: false } }
keep { |schema| schema.create_table(:u) { |t| t.column :name, :text } }
BLOCKS.each { |b| b.call(Schema.new) }
