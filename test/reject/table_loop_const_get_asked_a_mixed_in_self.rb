# const_get hands the table to a method of a module mixed into Array, which
# answers it, and the program appends to it ahead of the loop. (CRuby prints
# true.)
module Got
  def get = self
end
class Array
  include Got
end
module Declares
  def field(name) = attr_accessor(name)
end
class Grown
  extend Declares
  LIST = [:up, :down]
  def self.grab(names) = Grown.const_get(names[0]).get
  grab(["LIST"]) << :side
  LIST.each { |name| field(name) }
end
p Grown.new.respond_to?(:side)
