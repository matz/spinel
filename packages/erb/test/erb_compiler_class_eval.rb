# A program that requires "erb/compiler" and "digest" compiles a block
# with a def that a class method hands to class_eval.
require "erb"
require "erb/compiler"
require "digest"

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
puts ERB.new("a <%= x %>").src.size > 0
