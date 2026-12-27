# An open File or Dir is a path where a path is taken, and File.split.
require "pathname"
require "tempfile"
f = File.open(__FILE__)
p File.path(f) == __FILE__
p Pathname.new(f).to_s == __FILE__
p File.exist?(f), File.basename(f), File.extname(f), File.dirname(f) == File.dirname(__FILE__), File.join("a", f) == File.join("a", __FILE__), File.read(f).size > 3
p File.expand_path(f) == File.expand_path(__FILE__), File.size(f) == File.size(__FILE__), File.stat(f).file?, File.file?(f), File.split(f).last, File.realpath(f) == File.realpath(__FILE__)
p Dir.exist?(f), File.identical?(f, __FILE__), File.readable?(f), File.directory?(f), File.zero?(f)
File.open(f) { |g| p g.path == __FILE__ }
Tempfile.create("x") { |t| p Pathname.new(t).to_s == t.path; File.write(t, "hi"); p File.read(t); p Pathname(t).size }
t = Tempfile.new("y"); p File.path(t) == t.path, Pathname.new(t).to_s == t.path
d = Dir.new("."); p File.path(d)
p File.split("/a/b"), File.split("a"), File.split("/"), File.split(""), File.split("a//b/")
p File.respond_to?(:split), File.split(Pathname.new("x/y"))
[-> { File.split }, -> { File.split(1) }, -> { File.path(IO.pipe[0]) }, -> { File.path(File.stat(".")) }].each do |b|
  b.call
rescue ArgumentError, TypeError => err
  p err.class, err.message
end
