# Marshal's functions by a computed name and with a splat
def pass(target, name, *args, &block) = target.__send__(name, *args, &block)
def load_of(*args) = Marshal.load(*args)
def dump_of(*args, &block) = Marshal.dump(*args, &block)

p pass({a: 1}, :fetch, :a), pass({a: 1}, :fetch, :b) { 2 }
target = [Marshal, String][ARGV.size]
text = dump_of([1, "two"])
p pass(target, :load, text), pass(target, :load, text) { 3 }
p load_of(text), load_of(dump_of({k: nil}, -1)), Marshal.load(dump_of(1.5) { 3 })
File.open(IO::NULL, "w") { |f| p dump_of(1, f).equal?(f) }
[[], [1, 2, 3, 4]].each do |args|
  load_of(*args)
rescue ArgumentError => e
  puts e.message
end
begin
  dump_of(1, nil)
rescue TypeError => e
  puts e.message
end
p Marshal.load(Marshal.dump(42, -1) { raise "unused" })
File.open(IO::NULL, "w") do |f|
  p dump_of(1, f, -1) { raise "unused" }.equal?(f)
end
