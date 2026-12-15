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

f = File.open(__FILE__)
check(f, :size)
p f.probe { |n| n }
if ARGV.empty?
  class File
    undef_method :size, :probe
  end
end
check(f, :size)
begin
  p f.probe { |n| n }
rescue NoMethodError
  p :missing_probe
end
begin
  p [f, 1][0].size { |n| n } == File.size(__FILE__)
rescue NoMethodError
  p :missing_boxed
end
p STDOUT.size { |n| n }
p File.stat(__FILE__).size == File.size(__FILE__)
f.close
