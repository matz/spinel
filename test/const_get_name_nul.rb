def try
  p yield
rescue NameError, TypeError => e
  p [e.class, e.message.tr("\0", "0")]
end

[Float, Object, Math].each do |k|
  ["DIG\0x", "PI\0", "RUBY_VERSION\0Extra", "\0", "PI", "DIG"].each { |n| try { k.const_get(n) }; try { k.const_defined?(n) } }
end
["Math::PI\0x", "DIG\0x", "DIG\0::Other", "::Math::PI\0x"].each do |n|
  p Float.const_get(n)
rescue NameError => e
  p e.message.tr("\0", "0"), e.name, e.receiver
end

module Box; end
def write(n)
  Box.const_set(n, 123)
end
write("DYNAMIC")
["DYNAMIC\0x"].each do |n|
  p Box.const_get(n)
rescue NameError => e
  p e.name
end
