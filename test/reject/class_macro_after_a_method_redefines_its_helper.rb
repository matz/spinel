# A class-body macro calls a helper on self that a method run in the class
# body before it redefines, with a def nested in its body (`def Base.sfx`).
# The walk's record has no version of that def yet, so the macro would
# take the old helper's answer: CRuby defines title_b. Refused.
module Macros
  def column(name) = define_method("#{name}_#{sfx}") { 1 }
  def sfx = "a"
end
def redo_sfx = (def Base.sfx = "b")
class Base
  extend Macros
  redo_sfx
  column :title
end
p Base.instance_methods(false)
