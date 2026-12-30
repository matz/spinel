# exit and rand sent by a run-time name to a call's answer: the receiver is evaluated once, whatever class it is of.
class R; end
class Bare < BasicObject; end
LIST = [R.new, 3, Object, Random.new(4), Bare.new]
def receiver(i)
  puts "recv #{i}"
  LIST[i]
end
def ex = begin; yield; rescue SystemExit => e; "exit #{e.status}"; rescue NoMethodError; "nome"; end
5.times do |i|
  puts ex { receiver(i).__send__(["rand", "x"][ARGV.size]); "ran" }
  puts ex { receiver(i).__send__("ex#{"it"[ARGV.size, 2]}", *[]); "ran" }
end
i = -1
puts ex { [R.new, 3, 4][i += 1].send(["exit", "x"][ARGV.size], 3) }
p i
p receiver(1).send(["rand", "x"][ARGV.size], 1)
