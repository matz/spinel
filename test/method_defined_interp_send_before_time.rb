# An interpolated __send__ whose literal parts cannot match any mutator or
# send-family name (such as `"#{name}="`) must not block folding `require "time"`
# `unless method_defined?` guards even when defined earlier (#14621).
class AttrHost
  attr_accessor :title

  def restore_attribute!(name, val)
    __send__("#{name}=", val)
  end
end

require "time"

h = AttrHost.new
h.restore_attribute!("title", "ok")
t = Time.parse("2024-01-02T03:04:05Z")
puts h.title
puts t.xmlschema
puts t.iso8601
