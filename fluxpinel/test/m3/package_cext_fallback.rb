# The racc package has its parser core as a C extension, which Fluxpinel
# does not load: racc/parser then runs its parser in Ruby
require "racc/parser"
p Racc::Parser
require_relative "../../../packages/racc/test/calc/calc_parser"

c = Calc.new
p c.parse("1 + 2 * 3")
p c.parse("(1 + 2) * 3 - -4")
p c.parse("10 / 3")
begin
  c.parse("1 +")
rescue Racc::ParseError => e
  p e.class
  puts e.message
end

class Lexed < Calc
  def each_token
    @q.each { |t| yield t }
  end
  def parse_yy(str)
    @q = str.scan(/\d+|\S/).map { |t| t =~ /\d/ ? [:NUMBER, t.to_i] : [t, t] }
    @q << [false, "$end"]
    yyparse(self, :each_token)
  end
end
p Lexed.new.parse_yy("7 * (2 + 3)")
