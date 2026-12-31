# JSON.generate with options walks the value by a JSON::State.
# present: sp_State_configure
# present: sp_State___emit
require "json"
puts JSON.generate({ "a" => [1, nil] }, space: " ")
