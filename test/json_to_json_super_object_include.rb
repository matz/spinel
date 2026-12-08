# A module included into Object whose to_json supers into json's
# Object#to_json.
require "json"

module M
  def to_json(state = nil, *)
    "m:" + super(state)
  end
end
Object.include(M)

class Bar
  def to_s = "bar"
end
p Object.new.to_json.start_with?("m:\"#<Object:")
p Bar.new.to_json
p :sym.to_json
p 5.to_json, "s".to_json, nil.to_json, [1].to_json, {"a" => 1}.to_json
p JSON.generate([Bar.new, 1])
