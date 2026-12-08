# ActiveSupport's ToJsonWithActiveSupportEncoder: a module mixed into Object
# whose to_json supers into json's Object#to_json.
require "json"

module Enc
  def to_json(options = nil)
    if options.is_a?(::JSON::State)
      super(options)
    else
      "enc:" + super()
    end
  end
end
class Object; prepend Enc; end

class Bar
  def to_s = "bar"
end
p Object.new.to_json[0, 14]
p Bar.new.to_json
p JSON.generate([Bar.new])
p :sym.to_json
p 5.to_json, "s".to_json, nil.to_json, [1].to_json, {"a" => 1}.to_json
