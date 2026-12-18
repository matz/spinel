# spinel: not-cruby -- CRuby defines todo_id!= (the residual changed the String); Spinel raises NotImplementedError before the define_method
# As class_body_macro_residual_string_guard_raises, where the macro names the
# method by an interpolation of the String the residual changed.
class Registry
  def self.cols = (@cols ||= [])
  def self.add(c) = cols << (c << "!")
end
module Macros
  def belongs_to(name)
    fk = "#{name}_id"
    Registry.add(fk)
    define_method("#{fk}=") { |v| v }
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
