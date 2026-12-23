# A bare `name` in a class method answers the class's name as bytes
# (sp_class_name_or_nil), never a String handle. Here self is a boxed class
# value (each model of an Array nothing typed), so the call's plan is a
# dispatch over the program's own instance methods called name (Dialect's,
# the bundled sqlite3's): interpolated beside a ternary of literals, the
# handle it was taken for was a const char * in an sp_String * slot.
require "sqlite3" if defined?(NO_SUCH_SQLITE)

class Dialect
  def name = "sqlite"

  def each(db, *values, &block)
    db.each_row(@sql, values, &block)
  end
end

class Model
  def self.seen = (@seen ||= [])
  def self.models = Model.seen.reject { |model| model.table_name.nil? }
  def self.table_name = @table_name
  def self.problems = Model.models.flat_map { |model| model.schema_problems }

  def self.schema_problems
    actual = { "id" => { "notnull" => 1 } }
    found = []
    { "id" => true, "title" => false }.each do |column, null|
      row = actual[column]
      if row.nil?
        found << "#{name}: #{column} missing"
      elsif (row["notnull"] == 0) != null
        found << "#{name}: #{column} #{row["notnull"] == 1 ? "may not" : "may"} be null"
      end
    end
    found
  end
end

class Record < Model
end

puts Dialect.new.name
p Model.problems
puts Record.schema_problems

class Named
  def self.name = "custom"
  def self.label = "#{name}/#{self.name}"
end
puts Named.label
