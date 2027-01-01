# A run-time path with a segment no constant is named stops there: the
# NameError names that segment in the scope reached. A Symbol name with a
# NUL byte is NameError#name whole.

module Outer
  class Inner; end
end

def look(mod, path)
  p mod.const_get(path)
rescue NameError => e
  puts e.message
  p e.name.to_s, e.receiver
end

look(Float, "Missing::PI")
look(Float, "Missing::PI\0x")
look(Float, "Float::Missing::PI")
look(Float, "Math::Missing::PI")
look(Object, "Missing::PI")
look(Object, "Outer::Nope::X")
look(Object, "Outer::Inner::Nope::X")
look(Outer, "Inner::Nope::X")
look(Outer, "Inner")

# A segment that is a constant of CRuby or of the program leaves the path
# whole.
ORV ||= 5
Outer::PT, Other = 7, 8

def whole(path)
  Object.const_get(path)
rescue NameError, TypeError => e
  puts e.message
end

def names(path)
  Object.const_get(path)
rescue NameError, TypeError => e
  p e.message.include?(path)
end

whole("File::Stat::Nope")
whole("Encoding::Converter::Nope")
whole("Enumerator::Lazy::Nope")
whole("IO::WaitReadable::Nope")
names("ORV::Nope")
names("Outer::PT::Nope")

def get_sym(name)
  Float.const_get(name)
rescue NameError => e
  p e.name
end

def have_sym(name)
  p Float.const_defined?(name)
rescue NameError => e
  p e.name
end

get_sym(:"DIG\0x")
get_sym("DIG\0x".to_sym)
have_sym(:"DIG\0x")
have_sym("DIG\0x".to_sym)
