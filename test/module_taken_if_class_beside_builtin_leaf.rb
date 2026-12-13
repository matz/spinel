class Regexp::Lexer
  def self.name_of = "regexp lexer"
end
module Parser
  if true
    class Lexer
      def self.name_of = "parser lexer"
    end
  end
  if RUBY_ENGINE == "nope"
    X = 1
  elsif true
    class Token
      def self.name_of = "parser token"
    end
  end
  unless true
    Y = 2
  else
    module Util
      def self.name_of = "parser util"
    end
  end
end
class Regexp::Token
  def self.name_of = "regexp token"
end
module Outer
  module Inner
    if true
      class Util
        def self.name_of = "outer inner util"
      end
    end
  end
end
puts Regexp::Lexer.name_of
puts Parser::Lexer.name_of
puts Parser::Token.name_of
puts Regexp::Token.name_of
puts Parser::Util.name_of
puts Outer::Inner::Util.name_of
p Parser.constants.sort
