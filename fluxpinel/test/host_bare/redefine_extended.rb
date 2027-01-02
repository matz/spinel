# A script that defines a method again that a compiled class has from
# Enumerable by extend: compiled code calls the one of the class, so the
# definition is an error (docs/design.md, section 5.1). CRuby takes each one,
# so the answer is in the .expected file.

def tried
  yield
  puts "defined"
rescue NotImplementedError => e
  puts e.message
end

tried { def (Bare::Shelf).map = [0] }
tried { class << Bare::Shelf; def map = [0]; end }
tried { Bare::Shelf.define_singleton_method(:map) { [0] } }
p Bare.shelved(0), Bare.shelved(1)
