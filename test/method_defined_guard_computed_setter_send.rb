# A send whose name is built at run time but ends in a literal `=` calls a writer: it defines nothing, so a library's
# `unless method_defined?(...)` guard after `require "json"` still folds
require "json"
require "time"

class Record
  attr_accessor :title

  def restore(name, value)
    __send__("#{name}=", value)
    self
  end
end

puts Time.at(0).utc.iso8601
puts Time.at(0).utc.xmlschema(2)
p Record.new.restore("title", "t").title
