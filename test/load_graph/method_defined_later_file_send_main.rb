# A computed __send__ in a method defined later in main.rb or in a later
# region-0 required file must not block folding Time's `unless method_defined?`
# guards inside an earlier `require "time"` (#14621).
require_relative "method_defined_later_file_send_base"
require_relative "method_defined_later_file_send_conn"

class LaterMain
  def forward(name)
    __send__(name)
  end
end

t = Time.parse("2024-01-02T03:04:05Z")
puts t.xmlschema
puts t.iso8601
