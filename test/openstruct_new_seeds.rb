# spinel: gc-stress
require "ostruct"
h = {one: 1}
p OpenStruct.new(**h).one
p OpenStruct.new(a: (puts :a; 1), **h, b: (puts :b; 2)).to_h
p OpenStruct.new({a: 1, **{"b" => 2}}).to_h
p OpenStruct.new({:'a"b' => 3}).to_h
p OpenStruct.new(nil).to_h
