# K.extend(M) at the top level where the class body holds `extend M` under
# a condition that did not run, after another extend: M goes in front.
module Speak
  def hello = "speak"
end
module Loud
  def hello = "loud"
end
class Console
  extend Loud if ARGV.size > 99
end
Console.extend(Speak)
p Console.hello
Console.extend(Loud)
p Console.hello
Console.extend(Speak)
p Console.hello
