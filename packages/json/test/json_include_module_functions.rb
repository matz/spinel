# JSON's module functions are private methods of whatever includes JSON, as
# in CRuby (ruby/json's own tests `include JSON`), and JSON's error classes
# are reached by their bare names there and inside `module JSON`.
require "json"
class Includer
  include JSON
  def run
    p parse('{"a":[1,2.5,null]}')
    p parse('{"a":1}', symbolize_names: true)
    p generate({ "b" => [true, nil] })
    puts pretty_generate([1, { "c" => 2 }])
    p dump([1, "x"])
    begin
      parse("{")
    rescue ParserError => e
      p e.class
    end
    p NestingError.ancestors.include?(ParserError)
  end
end
Includer.new.run
p Includer.private_method_defined?(:parse), Includer.new.respond_to?(:generate)
module JSON
  def self.include_probe = [ParserError, GeneratorError]
end
p JSON.include_probe
