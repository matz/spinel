k = :cause
begin; raise(RuntimeError.new("e"), k => nil); rescue => e; puts "#{e.class}: #{e.message}"; end
h = {cause: nil}
begin; raise(RuntimeError.new("e"), **h); rescue => e; puts "#{e.class}: #{e.message}"; end
