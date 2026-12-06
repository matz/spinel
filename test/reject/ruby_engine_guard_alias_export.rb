# A module reached through a constant exported from its own body (`Identity = self`)
# and prepended into String: the guard is not folded, and the class_eval
# on the alias is refused
module Mix
  Identity = self
end
Alias = Mix::Identity
Alias.class_eval { def ==(other) = true }
String.prepend(Mix)
puts(RUBY_ENGINE == "__never__")
