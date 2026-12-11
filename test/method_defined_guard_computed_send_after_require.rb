# A def written after the `require` whose file holds a `method_defined?` guard has not run when the guard is folded,
# whatever it sends: time.rb's guards fold beside a fully computed send, with json required first (#14625)
require "json"
require "time"

class Record
  attr_accessor :title

  def restore(name, value)
    __send__(name, value)
    self
  end
end

puts Time.at(0).utc.iso8601
puts Time.at(0).utc.xmlschema(3)
p Record.new.restore(:title=, "t").title
