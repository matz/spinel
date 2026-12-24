# NoMethodError's initialize is the program's, and appends to the receiver it
# is given, which is the table, ahead of the loop. (CRuby prints true.)
class NoMethodError
  def initialize(msg, name, receiver:)
    super(msg, name)
    receiver << :side
  end
end
module Declares
  def field(name) = attr_accessor(name)
end
class Grown
  extend Declares
  LIST = [:up, :down]
  def self.grab(names) = NoMethodError.new("no", :to_h, receiver: Grown.const_get(names[0]))
  grab(["LIST"])
  LIST.each { |name| field(name) }
end
p Grown.new.respond_to?(:side)
