# A stream with a preset dictionary: NeedDict from every way to inflate it,
# #add_dictionary to have it found by itself, and #set_dictionary, whose
# output waits for the next call. And inflate's buffer:.
require "zlib"
def try
  p yield
rescue Zlib::Error, TypeError, ArgumentError, FrozenError => e
  puts "#{e.class}: #{e.message}"
end
def deflated(dict, text)
  z = Zlib::Deflate.new
  z.set_dictionary(dict)
  z.deflate(text, Zlib::FINISH)
end
X = deflated("hello", "hello hello")
Y = deflated("other", "other one")
try { Zlib.inflate(X) }
try { Zlib::Inflate.inflate(X) }
try { Zlib::Inflate.new.inflate(X) }
try { Zlib::Inflate.new << X }
try { Zlib.inflate(X[0, 4]) }
try { Zlib.inflate(X[0, 6]) }

def with(*dicts)
  i = Zlib::Inflate.new
  dicts.each { |d| i.add_dictionary(d) }
  i
end
p with("hello").class
try { with("hello").inflate(X) }
try { with("nope").inflate(X) }
i = with("nope", "other", "hello")
p i.inflate(X)
i.reset
p i.inflate(Y)
i = with("hello")
i << X
p i.finish
try { with(5) }
i = with(nil)
try { i.inflate(X) }
i.add_dictionary("hello")
p i.inflate("")
big = "0123456789abcdef" * 4000 + "the end"
try { with(big).inflate(deflated(big, "the end of the end")) }

def asked(x = X)
  i = Zlib::Inflate.new
  begin
    i.inflate(x)
  rescue Zlib::NeedDict
    i.set_dictionary("hello")
  end
  i
end
i = asked
p i.finished?, i.total_out, i.inflate(""), i.finished?, i.total_out
p asked.finish
i = asked(X + "tail")
p i.inflate(""), i.finish
i = asked(X + "tail")
p i.finish, i.finish
i = asked(X[0..-3])
try { i.finish }
i = asked(X[0..-3])
p i.inflate(X[-2..]), i.finish

A = Zlib.deflate("abc" * 10)
b = +"old"
i = Zlib::Inflate.new
p i.inflate(A[0, 3], buffer: b).equal?(b), b
i.inflate(A[3..], buffer: b)
p b, b.encoding
b = +"old"
p Zlib::Inflate.new.inflate(A, buffer: b) { |c| p c }, b
p Zlib::Inflate.new.inflate(A, buffer: nil)
try { Zlib::Inflate.new.inflate(A, buffer: 5) }
try { Zlib::Inflate.new.inflate(A, buffer: "old".freeze) }
