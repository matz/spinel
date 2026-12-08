# spinel: not-cruby -- CRuby removes or rebinds Box::Kind; Spinel compiled the constants as bound once and raises NotImplementedError instead
# A class-body macro's residual reads a constant (`Lib::HasMany`), which
# the compiler takes as bound once although the program sends computed
# names; so are the program's other constants (`Box::Kind`). A
# computed-name send that reaches a call that could change such a constant
# -- remove_const, or an eval of a String -- raises NotImplementedError;
# any other name dispatches as before. The names are made at run time, as
# no symbol literal of the program spells them. (A const_set takes two
# arguments, and a computed send of two already keeps every constant from
# being bound once.)
module Lib
  HasMany = Struct.new(:name)
  module Macros
    def has_manys = (@has_manys ||= [])
    def has_many(name)
      has_manys << Lib::HasMany.new(name.to_s)
      define_method(name) { name.to_s }
    end
  end
end
class Todo
  extend Lib::Macros
  has_many :comments
end
class Box
  Kind = 1
  def self.label(x = nil) = "box class #{x}"
  def label(x = nil) = "box #{x}"
end
i = ARGV.size
nm = [:remove_const, :label][i]
begin
  p Box.send(nm, :Kind)
rescue NotImplementedError => e
  puts e.message
end
nm = [:module_eval, :label][i]
begin
  p Box.send(nm, "Kind = 2")
rescue NotImplementedError => e
  puts e.message
end
nm = [:class_eval, :label][i]
begin
  p Box.__send__(nm, "Kind = 3")
rescue NotImplementedError => e
  puts e.message
end
nm = [:instance_eval, :label][i]
begin
  p Box.send(nm, "4")
rescue NotImplementedError => e
  puts e.message
end
nm = [:eval, :label][i]
begin
  p Box.new.send(nm, "Box::Kind = 5")
rescue NotImplementedError => e
  puts e.message
end
p Box.send([:label, :x][i])
p Todo.new.comments
p Todo.has_manys
p Box::Kind
