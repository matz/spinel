# spinel: reject-define-method-name
# The macro writes the local again after the residual and names the method
# by what it holds then: a guard comparing the local with the bytes the
# residual read would raise in a program CRuby runs, so the define_method
# is refused as before.
class Registry
  def self.cols = (@cols ||= [])
  def self.keep(c) = cols << c
end
module Macros
  def belongs_to(name)
    fk = "#{name}_id"
    Registry.keep(fk)
    fk = "#{name}_key"
    define_method(fk) { 1 }
  end
end
class Comment
  extend Macros
  belongs_to :todo
end
p Comment.instance_methods(false)
