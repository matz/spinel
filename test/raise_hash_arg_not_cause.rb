def t; yield; rescue Exception => e; puts "#{e.class}: #{e.message}"; end
t { raise(RuntimeError, "w", zz: 2) }
t { raise("m", zz: 2) }
k = :zz
t { raise(RuntimeError, "w", {k => 2}) }
