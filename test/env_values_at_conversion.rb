# Conversion runs after argument evaluation, just before each ENV read.
class EnvReadName
  def to_str
    puts "convert"
    GC.start
    ENV["SPINEL_ENV_VALUES_AT_732"] = "after"
    "SPINEL_ENV_VALUES_AT_732"
  end
end
name = "SPINEL_ENV_VALUES_AT_732"
ENV[name] = "before"
env = ENV
p env.values_at(name, EnvReadName.new, (puts "last"; name))
keys = [1]
begin
  p ENV.values_at(*keys)
rescue TypeError => e
  puts e.message
end
p({name => 1}.values_at(*keys))
ENV.delete(name)

# An earlier conversion error wins over a later, statically invalid name.
begin
  ENV.values_at("bad\0name", 1)
rescue ArgumentError => e
  puts e.message
end

ENV[name] = "before"
boxed = [ENV, {}][ARGV.size]
p boxed.values_at(name, EnvReadName.new, name)
p ENV.values_at((puts "key"; name), &(puts "block"; nil))
ENV.delete(name)

class EnvClassKey
  def self.to_str
    puts "class key"
    GC.start
    "SPINEL_ENV_VALUES_AT_732"
  end
end
ENV[EnvClassKey] = "class"
p ENV.values_at(EnvClassKey)
ENV.delete(name)
