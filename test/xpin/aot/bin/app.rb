# The program of the project. It runs in CRuby, in the interpreter, and in
# the binary of `xpin build`, where Tally is native code.
require_relative "../lib/tally"

tally = Tally.of("words", %w[b a b c b])
tally.add("a", 4)
p tally.name, tally.count("b"), tally.count("z"), tally.total
tally.each_word { |word, n| puts "#{word}=#{n}" }
p ARGV
# a class of the program beside the native one, and a method that the
# program adds to the native class
class Tally
  def report
    "#{name}: #{total}"
  end
end
puts tally.report
# a large Integer is the same in each run
p 2**70 + tally.total
