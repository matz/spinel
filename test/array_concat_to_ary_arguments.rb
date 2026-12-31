$events = []
class Optional
  def to_ary(v = ($events << :default; 2))
    $events << :body
    [v]
  end
end
class Required
  def to_ary(v)
    $events << :bad
    [v]
  end
end
class Kw
  def to_ary(k: 3) = [k]
end
class More
  def to_ary(*r) = [r.length]
end
class NeedsKw
  def to_ary(k:) = [k]
end
p [0].concat(Optional.new, Kw.new, More.new)
a = [1]
begin
  a.concat(Optional.new, Required.new, ($events << :arg; [9]))
rescue ArgumentError => e
  p e.message
end
p a
begin
  a.freeze.concat(Required.new, [3])
rescue StandardError => e
  p e.class
end
begin
  p [0].concat(NeedsKw.new, [3])
rescue ArgumentError => e
  p e.message
end
p $events

class Parts
  def to_ary(v = 1) = [v]
end
class Child < Parts
  def to_ary = [9]
end
p Child.new.class
parts = Parts.new
p [0].concat(parts, [3])
class Parts
  def to_ary = ARGV.empty? ? [2] : false
end
p [0].concat(parts, [3])

class Source
  def pair(v = raise("boom"))
    [v, __callee__]
  end
  alias to_ary pair
  def append
    p [0].concat(self, [3])
  rescue StandardError => e
    p e.class, e.message
    p pair(0)
  end
end
class Override < Source
  def to_ary = [9]
end
Source.new.append
Override.new.append

class A
  def step(n) = :base
  def run(n = 0) = step(n)
end

class Label
  attr_reader :text
  def initialize = (@text = "bound")
end

class B < A
  def tag = __callee__
  # The default must run before the alias handoff even beyond 64 slots.
  def impl(n, t = tag,
           a0=0, a1=0, a2=0, a3=0, a4=0, a5=0, a6=0, a7=0, a8=0, a9=0,
           a10=0, a11=0, a12=0, a13=0, a14=0, a15=0, a16=0, a17=0, a18=0, a19=0,
           a20=0, a21=0, a22=0, a23=0, a24=0, a25=0, a26=0, a27=0, a28=0, a29=0,
           a30=0, a31=0, a32=0, a33=0, a34=0, a35=0, a36=0, a37=0, a38=0, a39=0,
           a40=0, a41=0, a42=0, a43=0, a44=0, a45=0, a46=0, a47=0, a48=0, a49=0,
           a50=0, a51=0, a52=0, a53=0, a54=0, a55=0, a56=0, a57=0, a58=0, a59=0,
           a60=0, label=Label.new, check=(GC.start; 0))
    p label.text
    n == 0 ? t : __callee__
  end
  alias step impl
end

p A.new.run
p B.new.run
p B.new.run(1)
p B.new.step(1)

class Uniform
  def tag = __callee__
  alias token tag
  def impl(x) = [x, __callee__]
  alias step impl
  def run = step(token)
end
class Replaced < Uniform
  def step(x) = [x, tag]
end
p Uniform.new.run
p Replaced.new.run

class Caller
  def tag = __callee__
  def step(x, extra = 0) = x
  def run = step(tag)
end

class Called < Caller
  def impl(x) = x == :probe ? __callee__ : x
  alias step impl
end

p Caller.new.run
p Called.new.run
p Called.new.step(:probe)
