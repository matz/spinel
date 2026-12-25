# File.new of a descriptor, with path:
File.open(__FILE__) { |f| p File.new(f.fileno, autoclose: false, path: "x").path }
File.open(__FILE__) { |f| g = File.new(f.fileno, "r", autoclose: false); p g.class, g.gets.size > 5, File.open(f.fileno, autoclose: false) { |h| h.class } }; p (File.new(999) rescue $!.class)
