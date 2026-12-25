h = {a: 1}
begin; h.each_value { |v| h[:c] = 3 }; rescue => e; puts e.class; end
p h
h = {a: 1}
begin; h.each_key { |v| h[:c] = 3 }; rescue => e; puts e.class; end
p h
