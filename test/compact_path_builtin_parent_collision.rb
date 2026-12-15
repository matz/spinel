# Two compact paths under builtin classes (String and Array here), written
# in one module body, are two classes, String::Helper and Array::Helper, as
# in CRuby: each is its builtin's constant, not the module's.
module Formatting
  class String::Helper
    def call = "string helper"
  end

  class Array::Helper
    def call = "array helper"
  end
end

puts String::Helper.new.call
puts Array::Helper.new.call
