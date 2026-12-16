# File::Constants is a module of its own, which IO includes: it stands in
# IO's ancestors ahead of Enumerable, and an IO is one.
p IO.ancestors.take_while { |a| a != Object }
p File.ancestors.take_while { |a| a != Object }
p IO.include?(File::Constants), File.include?(File::Constants), String.include?(File::Constants)
p File::Constants, File::Constants.class, File::Constants.name, File::Constants.to_s, File::Constants.inspect
m = File::Constants
p m, m == File::Constants, m.equal?(File::Constants), m.is_a?(Module), m.is_a?(Class), m.instance_of?(Module)
p IO < File::Constants, File < File::Constants, File <= File::Constants, String < File::Constants, File::Constants > IO
p File::Constants::RDONLY, File::Constants::WRONLY == File::WRONLY, IO::RDWR == File::Constants::RDWR
p $stdout.is_a?(File::Constants), File::Constants === $stdin, File::Constants === "s", File.open(__FILE__).kind_of?(File::Constants)
p IO.ancestors.include?(File::Constants), IO.ancestors.index(File::Constants), IO.included_modules.first(2)
p [File::Constants, Enumerable, Comparable].map(&:name)
h = { File::Constants => 1 }
p h[File::Constants], h
case $stdout
when File::Constants then p :io
else p :other
end
p File::Constants.ancestors
p defined?(File::Constants), File.const_defined?(:Constants), File.const_get(:Constants)
p File::Constants === "s", File::Constants === $stdout, File::Constants === nil, File::Constants === File.open(__FILE__)
x = [$stdout, "s", 1, nil, File.open(__FILE__), File.stat(__FILE__), [1], :a, 2.5, IO]
p x.map { |v| v.is_a?(File::Constants) }
p x.map { |v| File::Constants === v }
p x.map { |v| m === v }, m === $stderr
def io_like?(v) = v.kind_of?(File::Constants)
p io_like?($stdin), io_like?(3), io_like?(nil)
x.each do |v|
  case v
  when File::Constants then p :io
  else p :other
  end
end
p x.grep(File::Constants).size
