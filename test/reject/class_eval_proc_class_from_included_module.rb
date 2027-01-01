# Class here is the included module's, whose new may hand its block on.
module Inst
  def new = clone
end
module Zed
  class Class; end
end
class U
  include Zed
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
