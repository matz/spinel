make = ->(&b) { -> { b.call } }
first = make.call { 42 }
second = make.call { 17 }
GC.start
p first.call, second.call
p ->(&b) { -> { b.nil? } }.call.call

counter = ->(start, tick = -> { start += 1 }) { tick }.call(4)
p counter.call, counter.call
p ->(a:, b: -> { a }) { b }.call(a: 42).call
p ->(x: 1, &b) { proc { b.call(x) } }.call { |v| v + 2 }.call
p ->(x0,x1,x2,x3,x4,x5,x6,x7,x8,x9,x10,x11,x12,x13,x14,x15,x16,x17,x18,x19,x20,x21,x22,x23,x24,x25,x26,x27,x28,x29,x30,x31,x32,x33,x34,x35,x36,x37,x38,x39,x40,x41,x42,x43,x44,x45,x46,x47,x48,x49,x50,x51,x52,x53,x54,x55,x56,x57,x58,x59,x60,x61,x62,x63,x64){->{x64}}.call(0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23,24,25,26,27,28,29,30,31,32,33,34,35,36,37,38,39,40,41,42,43,44,45,46,47,48,49,50,51,52,53,54,55,56,57,58,59,60,61,62,63,64).call

f = ->(&b) do
  read = -> { b }
  p read.call.call
  b = 42
  read
end
p f.call { 1 }.call
