# Autoloaded files that a const_missing and a computed alias_method make reach each other's constants: each still loads
# after the file of its superclass or mixin, and after those that this one needs in turn.
class Finder
  def self.const_missing(name) = ::Object.const_get(name)
end
require_relative "autoload_superclass_chain_const_missing/kit"

t = Kit::Token.new
p Kit::Token.superclass, Kit::Token.superclass.superclass
p t.size, t.help, Kit::Token::LIMIT
p Kit::Extra.name
p Finder::String
