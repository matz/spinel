# JSON.generate(x) with no #to_json in the program compiles none of
# JSON::State's walk; a call with options does (json_generate_options_state).
# absent: sp_State_configure
# absent: sp_State___emit
# absent: sp_State_new
require "json"
puts JSON.generate({ "a" => [1, nil, 2.5] })
