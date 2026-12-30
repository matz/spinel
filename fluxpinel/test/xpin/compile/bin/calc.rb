# A program that spinel refuses: lib/formula.rb evaluates a String. The
# files of the program are in two directories, and the program reads its
# arguments, a library and the names of its main file.
require_relative "../lib/greet"
require_relative "../lib/formula"
require "json"

class GreetPath
  def to_path = "../lib/greet"
end
raise "loaded twice" if require_relative GreetPath.new

puts Greet.hello(ARGV.first || "world")
ARGV.drop(1).each { |src| puts "#{src} = #{Formula.value(src)}" }
puts JSON.generate({ "args" => ARGV.size })
p [$0, __FILE__, __FILE__ == $0]
raise unless Object.new.send(:initialize).nil?
