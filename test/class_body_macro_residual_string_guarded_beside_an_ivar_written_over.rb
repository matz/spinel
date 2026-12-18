# As class_body_macro_residual_string_guarded, where the macro first writes
# over an instance variable that held another String and then names a
# second method by that variable: the guarded String was never in it, so
# the expansion still checks the String and the program runs as in CRuby.
class Registry
  def self.cols = (@cols ||= [])
  def self.keep(c) = cols << c
end
module Macros
  def belongs_to(name)
    @other = "x"
    @other = :other
    fk = "#{name}_id"
    Registry.keep(fk)
    define_method(fk) { 1 }
    define_method(@other) { 2 }
  end
end
class Comment
  extend Macros
  belongs_to :todo
end
p Comment.instance_methods(false).sort
