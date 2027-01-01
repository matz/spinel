# Class here is the superclass's, whose new may hand its block on.
module Inst
  def new = clone
end
class Top
  class Class; end
end
class Sub < Top
W = Class.new {
  def hello = 1
}.new.hello
p W
end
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
