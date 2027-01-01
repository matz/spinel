# A module's own Class, and a method named new, say nothing of a Class.new written outside the module: its block's defs
# are the made class's, and a class_eval given a Proc elsewhere takes the Proc's.
require "erb"
require "erb/compiler"
require "digest"
module Inst
  def new = clone
end
module Zed
  class Class; end
  class Base; end
end
class Zed::Module; end
module Other
  class Zed; end
  class Under < Zed; end
end
W = Class.new {
  def hello = 1
}.new.hello
p W, Zed::Class.new.is_a?(Zed::Base), Other::Under.superclass
class Page
  def self.helpers(&block)
    class_eval(&block) if block
    self
  end
end
Page.helpers do
  def shout(text) = text.upcase
end
puts Page.new.shout("hi")
p Digest::SHA256.hexdigest("a")[0, 8]
