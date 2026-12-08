# A module mixed in by include is behind String, so a module that defines `==`
# does not change a RUBY_ENGINE == guard: it is folded to false. A module
# that defines `!=` is found before BasicObject#!=, so that guard is a
# run-time comparison
module M
  def ==(other) = true
  def !=(other) = true
end

Object.include(M)
String.include(M)

class Object
  include M
end

p(RUBY_ENGINE == "__never_an_engine__")
p(RUBY_ENGINE != "ruby")
