# spinel: gc-stress
class IO
  def size = yield 7
  def probe = yield :io
end

def check(io, name)
  p io.respond_to?(:size)
  p io.respond_to?(name, true)
  p io.size { |n| n } == File.size(__FILE__)
rescue NoMethodError
  p :missing_size
end

def probe(io)
  p io.respond_to?(:probe)
  p io.probe { |n| n }
rescue NoMethodError
  p :missing_probe
end

f = File.open(__FILE__)
check(f, :size)
probe(f)
if ARGV.empty?
  class File
    undef_method :size, :probe
  end
end
begin
  class File
    remove_method :size
  end
rescue NameError
  p :still_undefined
end
check(f, :size)
probe(f)
begin
  p [f, 1][0].size { |n| n } == File.size(__FILE__)
rescue NoMethodError
  p :missing_boxed
end
class File
  def probe = yield :file
end
probe(f)
p STDOUT.size { |n| n }
p File.stat(__FILE__).size == File.size(__FILE__)
f.close
