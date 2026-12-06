# spinel: not-cruby -- CRuby defines todo_id! (the residual changed the String); Spinel raises NotImplementedError before the define_method
# The residual `Registry.add(fk)` appends to the String the macro then
# names a method by. The expansion's check before that define_method finds
# other bytes and raises NotImplementedError, rather than defining a method
# of the old name silently. NotImplementedError is a ScriptError.
class Registry
  def self.cols = (@cols ||= [])
  def self.add(c) = cols << (c << "!")
end
module Macros
  def belongs_to(name)
    fk = "#{name}_id"
    Registry.add(fk)
    define_method(fk) { 1 }
  end
end
begin
  class Comment
    extend Macros
    belongs_to :todo
  end
rescue ScriptError => e
  puts "#{e.class}: #{e.message}"
end
p Registry.cols
