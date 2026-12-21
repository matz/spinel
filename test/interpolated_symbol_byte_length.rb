def component
  puts :once
  "x\0y"
end

tail = "tail"
sym = :"a\0#{tail}"
p sym.to_s.bytes
p sym == :a
p sym == :"a\0tail"
p :"#{component}z".to_s.bytes

# Empty interpolations leave only literal segments to fold.
p :"a\0#{}".to_s.bytes
p :"a\0#{}b".to_s.bytes
p :"a\0#{}b" == :"a\0b"
