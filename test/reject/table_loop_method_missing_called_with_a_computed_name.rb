# The program calls a method_missing that passes its name on with a name it
# computes, a NoMethodError's receiver, which is the table: it appends to it
# ahead of the loop. (CRuby prints true.)
class Stamp
  def initialize(sec) = @sec = sec
  def method_missing(name, *args) = @sec.send(name, *args)
end
module Declares
  def field(name) = attr_accessor(name)
end
class Grown
  extend Declares
  LIST = [:up, :down]
  def self.grab(names)
    Grown.const_get(names[0]).nope
  rescue NoMethodError => e
    Stamp.new(e).method_missing(["receiver", "name"][ARGV.size])
  end
  grab(["LIST"]) << :side
  LIST.each { |name| field(name) }
end
p Grown.new.respond_to?(:side)
