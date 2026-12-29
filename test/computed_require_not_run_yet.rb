# A method that requires a computed path, and a program that also calls methods by names made at run time, in a
# method_missing and an initialize. None of them runs before the files below are loaded, so those files run where
# their requires stand and their class bodies' macros are the calls they read as.
require_relative "computed_require_not_run_yet/kit"

t = Kit::Token.new
t.size = 3
p t.size, t.count, t.color, Kit::Token::LIMIT, Kit::Token.top
p Kit::Late.new.level, Kit::Late.name
p Proxy.new([1, 2]).size
p Adder.new(:+).value
puts Object.const_get(ARGV.fetch(0, "Loader"))
begin
  Loader.file(ARGV.fetch(1, "no/such/file"))
rescue LoadError
  puts "no such file"
end
