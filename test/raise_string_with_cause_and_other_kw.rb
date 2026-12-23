begin; raise("x", cause: nil, foo: 1); rescue Exception => e; puts "#{e.class}: #{e.message}"; end
