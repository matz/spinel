# A class a compact header puts under a builtin (`class Regexp::Lexer`)
# is not a member of another module: `Parser::Lexer` raises NameError
# where Parser holds no Lexer, as when the definition of one is in a
# branch ruled out at compile time.
class Regexp::Lexer
  def self.name_of = "regexp lexer"
end
module Parser
  if RUBY_ENGINE == "no such engine"
    class Lexer
      def self.name_of = "parser lexer"
    end
  end
end
module Other
  class Lexer
    def self.name_of = "other lexer"
  end
end
puts Regexp::Lexer.name_of
puts Other::Lexer.name_of
begin
  puts Parser::Lexer.name_of
rescue NameError => e
  puts e.message
end
begin
  v = Parser::Lexer.name_of
  p v
rescue NameError => e
  puts e.message
end
begin
  k = Parser::Lexer
  p k
rescue NameError => e
  puts e.message
end
p defined?(Parser::Lexer)
p Parser.const_defined?(:Lexer)
