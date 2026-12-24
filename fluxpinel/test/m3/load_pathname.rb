# load of a Pathname
require "pathname"; require "tmpdir"
Dir.mktmpdir { |d| f = File.join(d, "l.rb"); File.write(f, "puts :loaded\n"); p load(Pathname(f)), load(Pathname(f), true); o = Class.new { define_method(:to_path) { f } }.new; load(o) }
p (load(3) rescue [$!.class, $!.message]), (load(nil) rescue [$!.class, $!.message])
