# name=, version= and full_name of Gem::Specification
s = Gem::Specification.new
s.name = "x"
s.version = "1.0"
p s.name, s.version.to_s
p Gem::Specification.new("y", "2.0").full_name
