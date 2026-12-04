# A method a class-body macro calls defs, on every run, the class method
# the macro then reads for the name it defines (`def Base.sfx`). The run
# leaves the call as written ahead of its define_method (the frame makes
# no method of its own), and the name it made read the old method
# (CRuby: [:title_b]); refused.
module Macros
  def attribute(name)
    declare
    define_method("#{name}_#{sfx}") { name.to_s }
  end
end
class Base
  extend Macros
  def self.sfx = "a"
  def self.declare
    def Base.sfx = "b"
  end
  attribute :title
end
p Base.instance_methods(false).sort
