module Loud
  def loud = upcase + "!"
  def empty? = true
end
class String
  include Loud
end

def answer(object)
  if RUBY_ENGINE.start_with?("jr") || RUBY_ENGINE.end_with?("_test")
    object.singleton_class.include?(Kernel)
  else
    "plain"
  end
end

p answer(1).loud, "".empty?, "a".empty?
