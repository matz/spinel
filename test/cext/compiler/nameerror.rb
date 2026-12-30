require_relative "nameerror"

p NameFailure.error_class == NameError
[false, true].each do |binary|
  NameFailure.fail(binary)
rescue NameError => e
  p [e.class, e.name, e.message.bytes, e.message.encoding.name]
end
