# spinel: not-cruby -- CRuby sets Other::Alpha and Other::Beta; Spinel raises NotImplementedError at the const_set
# A const_set of a name only the run gives (a loop's block variable on
# another receiver, which the class-body unroll does not cover, and a
# String the run builds) raises NotImplementedError where it runs, after
# its operands, naming the name. NotImplementedError is a ScriptError.
module Other; end
begin
  module M
    %w[Alpha Beta].each { |n| Other.const_set(n, n.size) }
  end
rescue ScriptError => e
  puts "#{e.class}: #{e.message}"
end
n = "Z#{ARGV.size}"
begin
  Object.const_set(n, (puts "value"; 5))
rescue ScriptError => e
  puts "#{e.class}: #{e.message}"
end
