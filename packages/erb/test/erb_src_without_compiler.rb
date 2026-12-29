# spinel: not-cruby -- CRuby's ERB always has its compiler; Spinel's has it in a program that requires "erb/compiler".
# Without that require, src says what it needs.
require "erb"

begin
  ERB.new("a <%= name %>").src
rescue NotImplementedError => e
  puts e.message
end
