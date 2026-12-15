# A compact path under a builtin class, written inside a module, and one of
# the same leaf under another builtin at the top level are two classes, as
# in CRuby.
module Formatting
  class String::Helper
    def call = "string helper"
  end
end

class Array::Helper
  def call = "array helper"
end

puts String::Helper.new.call
puts Array::Helper.new.call
