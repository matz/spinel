# A Symbol passed inside a Hash argument past psb_collect's depth cap marks
# dyn so to_proc and &arg convert the Symbol at run time beside a Proc.

def f1(opts); f2(opts); end
def f2(opts); f3(opts); end
def f3(opts); f4(opts); end
def f4(opts); f5(opts); end
def f5(opts); f6(opts); end
def f6(opts); f7(opts); end
def f7(opts)
  p opts[:f].to_proc.call(41)
end

def g1(opts); g2(opts); end
def g2(opts); g3(opts); end
def g3(opts); g4(opts); end
def g4(opts); g5(opts); end
def g5(opts); g6(opts); end
def g6(opts); g7(opts); end
def g7(opts)
  p [1, 2].map(&opts[:f])
end

x1 = :succ
x2 = x1
x3 = x2
x4 = x3
x5 = x4
x6 = x5

f1({ f: x6 })
f1({ f: ->(x) { x * 10 } })

g1({ f: x6 })
g1({ f: ->(x) { x * 10 } })

# Deep local chain past depth 12 for to_proc
a1 = :succ
a2 = a1; a3 = a2; a4 = a3; a5 = a4; a6 = a5; a7 = a6
a8 = a7; a9 = a8; a10 = a9; a11 = a10; a12 = a11; a13 = a12
fn = ARGV.empty? ? a13 : ->(x) { x * 3 }
p fn.to_proc.call(41)
p [1, 2].map(&fn)
