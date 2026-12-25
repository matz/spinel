# &.respond_to? asks respond_to_missing? as . does, and nil skips the arguments.
class Proxy
  def respond_to_missing?(name, include_all = false) = name == :yo || (include_all && name == :hid) || super
end

def name
  puts "name"
  :yo
end

found = [Proxy.new, nil][ARGV.size]
gone = [nil, Proxy.new][ARGV.size]
sure = Proxy.new

[found, sure].each { |x| p x&.respond_to?(:yo), x&.respond_to?(:no), x&.respond_to?("yo") }
p found&.respond_to?(:hid), found&.respond_to?(:hid, true)
p found&.respond_to?(name)
p gone&.respond_to?(:yo)
p gone&.respond_to?(name)
p nil&.respond_to?(:yo)
p found&.respond_to?(:respond_to?)
p defined?(found&.respond_to?(:yo))
