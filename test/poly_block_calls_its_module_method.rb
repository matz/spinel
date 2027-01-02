# A block given to a call on a value of no known class, which calls a method of the module it is written in. A class whose
# method_missing forwards the block to another's instance_eval must not take it for its own.
class Wrap
  def initialize(body) = @body = body
  def method_missing(name, *args, &block) = @body.__send__(name, *args, &block)
  def respond_to_missing?(name, priv = false) = @body.respond_to?(name, priv)
end
class Builder
  def initialize(&block) = (@used = []; instance_eval(&block))
  def use(x) = @used << x
  def all = @used
end
module Modes
  module_function
  def sum(mode)
    bits = 0
    mode.split(",").each { |who| bits += mask(who) }
    bits
  end
  def mask(who) = who == "u" ? 4 : 2
end
module Names
  def self.list(text) = text.split(",").map { |x| tag(x) }
  def self.tag(x) = "<#{x}>"
end
def make(kinds, i) = kinds[i].new { use 1; use 2 }
def pick(list, i) = Modes.sum(list[i])
p make([Builder, 3], 0).all
p pick(["u,g", 7], 0), pick([nil, "g"], 1)
p Names.list(["a,b", 1].first)
def nth(list, i) = list[i]
module Tags
  def self.tag(x) = "[#{x}]"
  nth(["c,d", 7], 0).split(",").each { |x| p tag(x) }
end
class Marks
  def self.tag(x) = "(#{x})"
  nth(["e", 7], 0).split(",").each { |x| p tag(x) }
end
