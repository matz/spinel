# A class function called through a Method object made for the call, of a builtin class and of classes below one.
def t; p yield; rescue NameError, ArgumentError, TypeError => e; puts "#{e.class}: #{e.message}"; end
class T < Time; end
t { T.method(:at).call(0).class }
t { Time.method(:at).call(0).class }
t { T.method(:now).call.class }
t { T.method(:new).call(2000).class }
t { T.method(:gm).call(2000).year }
t { T.method(:utc).call(2000).class }
t { T.method(:local).call(2000).class }
t { T.method(:mktime).call(2000).class }



class S < String; end
t { S.method(:new).call("a").class }
t { S.method(:try_convert).call("a").class }
class A < Array; end
t { A.method(:new).call(2, 0).class }
t { A.method(:[]).call(2, 0).class }
class H < Hash; end
t { H.method(:[]).call([[1, 2]]).class }
class E < StandardError; end
t { E.method(:exception).call("a") }
t { E.method(:new).call("a") }
t { Math.method(:sqrt).call(4) }
t { Integer.method(:sqrt).call(17) }
t { File.method(:basename).call("a/b.rb", ".rb") }
t { Array.method(:new).call(2, 0) }
t { Array.method(:new).call(2) { |i| i * i } }
t { Comparable.method(:name).call }
t { Time.method(:now).call.class }
t { Dir.method(:pwd).call.class }
t { Regexp.method(:escape).call("a.b") }
t { String.method(:new).call("abc") }
t { String.method(:new)["abc"] }
t { Hash.method(:new).call(3)[1] }
t { Array.method(:new).(3, 1) }
t { Integer.method(:sqrt).call(*[25]) }
t { Integer.method(:sqrt).call }
t { Object.method(:new).call.class }
class Integer; def self.twice(x) = x * 2; end
t { Integer.method(:twice).call(4) }
module Math; def self.tri(x) = x * 3; end
t { Math.method(:tri).call(4) }
t { Math.method(:sin).call(0) }
