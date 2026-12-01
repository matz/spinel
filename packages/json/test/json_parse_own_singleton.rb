# A program's own JSON.parse, defined in `class << self`, answers its calls,
# with no options and with flag options alike.
require "json"
module JSON
  class << self
    def parse(s, opts = nil) = { "mine" => s, "opts" => opts }
  end
end
p JSON.parse("x")
p JSON.parse("y", symbolize_names: true)
p JSON.generate([1])
