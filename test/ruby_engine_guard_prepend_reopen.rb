# `prepend` in the body of a reopened String is in front of String#==
class String
  prepend(Module.new { def ==(other) = true })
end

p(RUBY_ENGINE == "__never_an_engine__")
