$stdin.close
begin; p $stdin.gets; rescue IOError => e; puts "IOError #{e.message}"; end
begin; p $stdin.read; rescue IOError => e; puts "IOError #{e.message}"; end
begin; p $stdin.getc; rescue IOError => e; puts "IOError #{e.message}"; end
begin; p STDIN.eof?; rescue IOError => e; puts "IOError #{e.message}"; end
