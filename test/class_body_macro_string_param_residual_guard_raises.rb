# spinel: not-cruby -- CRuby defines todo_id_x (the residual changed the String); Spinel raises NotImplementedError before the define_method
# A macro's String parameter, handed to a residual that appends to it and
# then read as a method's name: the expansion's check before that
# define_method finds other bytes and raises NotImplementedError, rather
# than defining a method of the old name (todo_id) silently.
class Registry
  def self.cols = (@cols ||= [])
  def self.add(c) = cols << (c << "_x")
end
module Macros
  def column(col)
    Registry.add(col)
    define_method(col) { 1 }
  end
end
begin
  class Todo
    extend Macros
    column "todo" + "_id"
  end
rescue ScriptError => e
  puts "#{e.class}: #{e.message}"
end
p Registry.cols
